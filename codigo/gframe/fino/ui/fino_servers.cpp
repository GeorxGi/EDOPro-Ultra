#include "../fino_internal.h"

namespace ygo {
namespace fino {

// fino_servers.cpp: Buscador de Servidores 100% personalizado, moderno y bilingue (EN/ES).
// Incluye modal moderno de Crear Sala, tooltips de filtros, clipping limpio y scrollbars arrastrables.
namespace {

enum ServerPopup {
	SP_NONE = 0,
	SP_SERVERS,
	SP_BANLIST,
	SP_CREATE_ROOM
};

struct SrvBtn {
	irr::core::recti rect;
	std::wstring label;
	std::wstring tooltip;
	int kind; // 0=top, 1=status_toggle, 2=rule_pill, 3=filter_action
	uint32_t id;
	SColor accent;
	bool primary;
	bool active;
};

struct CreateChip {
	irr::core::recti rect;
	std::wstring label;
	int kind; // 0=mode, 1=banlist_btn, 2=card_pool, 3=mr, 4=lp, 5=time, 6=toggle, 7=action
	uint32_t val;
	SColor accent;
	bool primary;
	bool active;
};

struct FilteredRoom {
	const RoomInfo* room;
	std::wstring banlist;
	std::wstring mode_str;
	std::wstring rule_str;
	bool is_custom;
};

struct ServerBrowserUI {
	bool orig_saved = false;
	irr::core::recti eb_nick_orig;
	irr::core::recti eb_room_orig;
	bool was_visible = false;

	irr::core::vector2di mouse{ -1, -1 };
	ServerPopup popup = SP_NONE;

	// Filtros de estado
	bool show_open = true;
	bool show_started = true;
	bool show_locked = false;
	int rule_filter = 0; // 0=All, 1=OCG, 2=TCG, 3=TCG/OCG

	// Seleccion y scroll suave
	uint32_t selected_room_id = 0;
	uint32_t last_click_room_id = 0;
	float last_click_t = -10000.f;

	float list_scroll = 0.f;
	float list_scroll_obj = 0.f;
	float list_max_scroll = 0.f;
	bool dragging_list_scroll = false;

	float pop_scroll = 0.f;
	float pop_scroll_obj = 0.f;
	float pop_max_scroll = 0.f;
	bool dragging_pop_scroll = false;

	// Estado del modal moderno "Crear Sala"
	int cr_mode = 0;       // 0=1v1 Single, 1=1v1 Match(Bo3), 2=2v2 Tag, 3=2v2 Relay
	int cr_banlist = 0;    // indice en cbHostLFList
	int cr_rule = 2;       // indice en cbRule (0=OCG, 1=TCG, 2=OCG/TCG, 3=Prerelease, 4=Any)
	int cr_mr = 4;         // indice en cbDuelRule (2=MR3, 3=MR4, 4=MR5, 5=Speed, 6=Rush, 7=GOAT)
	int cr_lp = 8000;
	int cr_time = 180;
	bool cr_tcg_rulings = false;
	bool cr_no_check = false;
	bool cr_no_shuffle = false;
	std::wstring cr_notes;
	std::wstring cr_pass;
	int cr_focus = 0;      // 0=ninguno, 1=notes, 2=password
	bool cr_banlist_open = false;
	std::vector<CreateChip> cr_chips;

	std::vector<SrvBtn> botones;
	std::vector<FilteredRoom> filtered;
	int count_open = 0;
	int count_duel = 0;
} SB;

constexpr int SB_LIST_X0 = 14, SB_LIST_X1 = 998, SB_LIST_Y0 = 104, SB_LIST_Y1 = 576;
constexpr int SB_ROW_H = 52, SB_ROW_STRIDE = 56;

bool ServidorActivo() {
	auto g = mainGame;
	return g && !g->dInfo.isInDuel && !g->is_building && g->wRoomListPlaceholder && g->wRoomListPlaceholder->isVisible();
}

irr::core::recti IntersectarRect(const irr::core::recti& a, const irr::core::recti& b) {
	irr::core::recti r = a;
	r.clipAgainst(b);
	return r;
}

void SincronizarWidgetsServidores() {
	auto g = mainGame;
	if(!g || !g->wRoomListPlaceholder)
		return;
	if(!SB.orig_saved) {
		if(g->ebNickNameOnline) SB.eb_nick_orig = g->ebNickNameOnline->getRelativePosition();
		if(g->ebRoomName) SB.eb_room_orig = g->ebRoomName->getRelativePosition();
		SB.orig_saved = true;
	}

	const bool vis = ServidorActivo();
	if(!vis) {
		if(SB.was_visible) {
			SB.was_visible = false;
			SB.popup = SP_NONE;
			SB.cr_banlist_open = false;
			SB.cr_focus = 0;
			SB.dragging_list_scroll = false;
			SB.dragging_pop_scroll = false;
			if(g->mTopMenu && !g->dInfo.isInDuel && !g->is_building)
				g->mTopMenu->setVisible(true);
			GUIUtils::ChangeCursor(g->device, irr::gui::ECI_NORMAL);
		}
		return;
	}
	if(!SB.was_visible) {
		SB.was_visible = true;
		SB.popup = SP_NONE;
		SB.cr_banlist_open = false;
		SB.cr_focus = 0;
		SB.dragging_list_scroll = false;
		SB.dragging_pop_scroll = false;
		SB.list_scroll = SB.list_scroll_obj = 0.f;
		GUIUtils::ChangeCursor(g->device, irr::gui::ECI_NORMAL);
		// Auto-cargar las salas del servidor seleccionado al entrar a la vista
		if(g->serverChoice && g->serverChoice->getSelected() >= 0 && !ServerLobby::is_refreshing.load())
			ServerLobby::RefreshRooms();
	}
	if(g->mTopMenu && g->mTopMenu->isVisible())
		g->mTopMenu->setVisible(false);

	// Ocultar todos los hijos legacy de wRoomListPlaceholder excepto ebNickNameOnline y ebRoomName
	const bool modalBloq = (SB.popup != SP_NONE) || (g->wRoomPassword && g->wRoomPassword->isVisible()) ||
						   (g->wMessage && g->wMessage->isVisible()) || (g->gSettings.window && g->gSettings.window->isVisible());

	const auto& children = g->wRoomListPlaceholder->getChildren();
	for(auto it = children.begin(); it != children.end(); ++it) {
		irr::gui::IGUIElement* ch = *it;
		if(!ch) continue;
		if(ch == g->ebNickNameOnline || ch == g->ebRoomName)
			continue;
		if(ch->isVisible())
			ch->setVisible(false);
	}
	g->wRoomListPlaceholder->setRelativePosition(g->Resize(0, 0, 1024, 640));

	if(g->ebNickNameOnline) {
		g->ebNickNameOnline->setVisible(!modalBloq);
		g->ebNickNameOnline->setRelativePosition(g->Resize(612, 12, 772, 36));
	}
	if(g->ebRoomName) {
		g->ebRoomName->setVisible(!modalBloq);
		g->ebRoomName->setRelativePosition(g->Resize(16, 62, 244, 86));
	}
}

void ReconstruirListaSalas() {
	SB.filtered.clear();
	SB.count_open = 0;
	SB.count_duel = 0;
	auto g = mainGame;
	if(!g) return;

	if(ServerLobby::is_refreshing.load())
		return;

	const std::wstring searchText = g->ebRoomName ? Utils::ToUpperNoAccents<std::wstring>(g->ebRoomName->getText()) : L"";
	const int banlistSel = g->cbFilterBanlist ? g->cbFilterBanlist->getSelected() : 0;

	static constexpr DeckSizes normal_sizes{ {40,60}, {0,15}, {0,15} };

	for(const auto& room : ServerLobby::roomsVector) {
		if(room.started) ++SB.count_duel;
		else ++SB.count_open;

		if(room.locked && !SB.show_locked) continue;
		if(!room.started && !SB.show_open) continue;
		if(room.started && !SB.show_started) continue;

		if(SB.rule_filter > 0 && SB.rule_filter != room.info.rule + 1)
			continue;

		if(banlistSel > 0 && (banlistSel - 1) < (int)gdeckManager->_lfList.size()) {
			if(room.info.lflist != gdeckManager->_lfList[banlistSel - 1].hash)
				continue;
		}

		if(!searchText.empty()) {
			bool match = Utils::ToUpperNoAccents(room.description).find(searchText) != std::wstring::npos;
			for(const auto& p : room.players) {
				if(match) break;
				if(Utils::ToUpperNoAccents(p).find(searchText) != std::wstring::npos)
					match = true;
			}
			if(!match) continue;
		}

		FilteredRoom fr;
		fr.room = &room;
		fr.banlist = L"—";
		for(const auto& lf : gdeckManager->_lfList) {
			if(lf.hash == room.info.lflist) {
				fr.banlist = lf.listName;
				break;
			}
		}
		fr.mode_str = epro::format(L"{}v{}{}{}", room.info.team1, room.info.team2,
								   (room.info.best_of > 1) ? epro::format(L" · Bo{}", room.info.best_of) : L"",
								   (room.info.duel_flag_low & DUEL_RELAY) ? L" · Relay" : L"");

		int rule = 5;
		const uint64_t duel_flag = ((uint64_t)room.info.duel_flag_low) | (((uint64_t)room.info.duel_flag_high) << 32);
		g->GetMasterRule(duel_flag & ~(DUEL_RELAY | DUEL_TCG_SEGOC_NONPUBLIC | DUEL_PSEUDO_SHUFFLE), room.info.forbiddentypes, &rule);
		if(rule == 6) {
			if(duel_flag == DUEL_MODE_GOAT) fr.rule_str = L"GOAT";
			else if(duel_flag == DUEL_MODE_RUSH) fr.rule_str = L"Rush";
			else if(duel_flag == DUEL_MODE_SPEED) fr.rule_str = L"Speed";
			else fr.rule_str = L"Custom";
		} else {
			fr.rule_str = epro::format(L"{}MR{}", (duel_flag & DUEL_TCG_SEGOC_NONPUBLIC) ? L"TCG " : L"", (rule == 0) ? 3 : rule);
		}

		fr.is_custom = !(rule == 5 && !room.info.no_check_deck_content && room.info.sizes == normal_sizes &&
						 !room.info.no_shuffle_deck && room.info.start_lp == 8000 && room.info.start_hand == 5 && room.info.draw_count == 1);

		SB.filtered.push_back(std::move(fr));
	}

	std::stable_sort(SB.filtered.begin(), SB.filtered.end(), [](const FilteredRoom& a, const FilteredRoom& b) {
		if(a.room->started != b.room->started)
			return !a.room->started;
		return a.room->id > b.room->id;
	});
}

void ConstruirBotonesServidores() {
	SB.botones.clear();
	auto g = mainGame;
	if(!g) return;

	const SColor oro(255, 230, 184, 74);
	const SColor slate(255, 140, 156, 188);
	const SColor emerald(255, 58, 198, 142);
	const SColor indigo(255, 114, 166, 245);
	const SColor amber(255, 236, 178, 68);

	// --- Barra superior (y: 0..48) ---
	SB.botones.push_back({ g->Resize(12, 9, 102, 39), Tr(L"← Back", L"← Volver"),
						   Tr(L"Return to main menu (Esc)", L"Volver al menú principal (Esc)"), 0, 1, oro, false, false });

	std::wstring srvName = Tr(L"Select server", L"Elegir servidor");
	if(g->serverChoice && g->serverChoice->getSelected() >= 0 && g->serverChoice->getSelected() < (int)ServerLobby::serversVector.size())
		srvName = ServerLobby::serversVector[g->serverChoice->getSelected()].name;
	SB.botones.push_back({ g->Resize(112, 9, 412, 39), srvName + L"  ▾",
						   Tr(L"Switch online server region or mode", L"Cambiar de servidor o región online"), 0, 2, oro, false, SB.popup == SP_SERVERS });

	const bool refreshing = ServerLobby::is_refreshing.load();
	SB.botones.push_back({ g->Resize(782, 9, 864, 39), refreshing ? Tr(L"Loading...", L"Cargando...") : Tr(L"Refresh", L"Actualizar"),
						   Tr(L"Reload rooms from the selected server", L"Recargar la lista de salas del servidor"), 0, 3, slate, false, false });
	SB.botones.push_back({ g->Resize(872, 9, 1012, 39), Tr(L"+ Create Room", L"+ Crear sala"),
						   Tr(L"Host a new online room with custom rules", L"Crear una sala online con reglas personalizadas"), 0, 4, oro, true, SB.popup == SP_CREATE_ROOM });

	// --- Barra de filtros (y: 56..94) ---
	SB.botones.push_back({ g->Resize(248, 62, 270, 86), L"×",
						   Tr(L"Clear search query", L"Limpiar texto de búsqueda"), 3, 1, SColor(255, 224, 96, 88), false, false });

	SB.botones.push_back({ g->Resize(280, 62, 356, 86), Tr(L"Open", L"Abiertas"),
						   Tr(L"Show open rooms waiting for players to join", L"Mostrar salas abiertas esperando jugadores"), 1, 1, emerald, false, SB.show_open });
	SB.botones.push_back({ g->Resize(362, 62, 446, 86), Tr(L"In Duel", L"En duelo"),
						   Tr(L"Show duels already in progress to spectate", L"Mostrar duelos en curso para espectear"), 1, 2, indigo, false, SB.show_started });
	SB.botones.push_back({ g->Resize(452, 62, 534, 86), Tr(L"Locked", L"Privadas"),
						   Tr(L"Include password-protected private rooms", L"Incluir salas privadas con contraseña"), 1, 3, amber, false, SB.show_locked });

	// Filtros de pool de cartas (All / OCG / TCG / TCG/OCG)
	struct RuleDef { const wchar_t* lbl; const wchar_t* tip_en; const wchar_t* tip_es; uint32_t id; };
	const RuleDef rules[] = {
		{ Tr(L"All", L"Todos"), L"Show rooms using any card pool", L"Mostrar salas con cualquier pool de cartas", 0 },
		{ L"OCG", L"Only rooms restricted to OCG cards", L"Solo salas restringidas a cartas OCG", 1 },
		{ L"TCG", L"Only rooms restricted to TCG cards", L"Solo salas restringidas a cartas TCG", 2 },
		{ L"TCG/OCG", L"Only rooms allowing both TCG and OCG cards", L"Solo salas que permiten cartas TCG y OCG", 3 }
	};
	int rx = 546;
	const int rws[] = { 48, 50, 50, 74 };
	for(int i = 0; i < 4; ++i) {
		SB.botones.push_back({ g->Resize(rx, 62, rx + rws[i], 86), rules[i].lbl,
							   Tr(rules[i].tip_en, rules[i].tip_es), 2, rules[i].id, oro, false, SB.rule_filter == (int)rules[i].id });
		rx += rws[i] + 4;
	}

	// Selector de Banlist
	std::wstring blLbl = Tr(L"Banlist: All", L"Banlist: Todas");
	if(g->cbFilterBanlist && g->cbFilterBanlist->getSelected() > 0) {
		const wchar_t* s = g->cbFilterBanlist->getItem(g->cbFilterBanlist->getSelected());
		if(s && s[0]) blLbl = std::wstring(L"Banlist: ") + s;
	}
	SB.botones.push_back({ g->Resize(784, 62, 1010, 86), blLbl + L"  ▾",
						   Tr(L"Filter rooms by Forbidden & Limited list", L"Filtrar salas por lista de prohibidas/limitadas"), 3, 2, slate, false, SB.popup == SP_BANLIST });
}

void InicializarEstadoCrearSala() {
	auto g = mainGame;
	if(!g) return;
	SB.cr_banlist_open = false;
	SB.cr_focus = 0;

	int t1 = 1, t2 = 1, bo = 1;
	try { if(g->ebTeam1) t1 = std::stoi(g->ebTeam1->getText()); } catch(...) {}
	try { if(g->ebTeam2) t2 = std::stoi(g->ebTeam2->getText()); } catch(...) {}
	try { if(g->ebBestOf) bo = std::stoi(g->ebBestOf->getText()); } catch(...) {}
	const bool rel = g->btnRelayMode && g->btnRelayMode->isPressed();
	if(rel) SB.cr_mode = 3;
	else if(t1 >= 2 || t2 >= 2) SB.cr_mode = 2;
	else if(bo >= 3) SB.cr_mode = 1;
	else SB.cr_mode = 0;

	SB.cr_banlist = (g->cbHostLFList && g->cbHostLFList->getSelected() >= 0) ? g->cbHostLFList->getSelected() : 0;
	SB.cr_rule = (g->cbRule && g->cbRule->getSelected() >= 0) ? std::min(4, g->cbRule->getSelected()) : 2;
	const int curMR = (g->cbDuelRule && g->cbDuelRule->getSelected() >= 0) ? g->cbDuelRule->getSelected() : 4;
	SB.cr_mr = (curMR >= 2 && curMR <= 7) ? curMR : 4;

	int lp = 8000, tm = 180;
	try { if(g->ebStartLP) lp = std::stoi(g->ebStartLP->getText()); } catch(...) {}
	try { if(g->ebTimeLimit) tm = std::stoi(g->ebTimeLimit->getText()); } catch(...) {}
	SB.cr_lp = (lp == 4000 || lp == 16000) ? lp : 8000;
	SB.cr_time = (tm == 0 || tm == 300 || tm == 600) ? tm : 180;

	SB.cr_tcg_rulings = g->chkTcgRulings && g->chkTcgRulings->isChecked();
	SB.cr_no_check = g->chkNoCheckDeckContent && g->chkNoCheckDeckContent->isChecked();
	SB.cr_no_shuffle = g->chkNoShuffleDeck && g->chkNoShuffleDeck->isChecked();
	SB.cr_notes = g->ebHostNotes ? g->ebHostNotes->getText() : L"";
	SB.cr_pass = g->ebServerPass ? g->ebServerPass->getText() : L"";
}

void ConstruirChipsCrearSala() {
	SB.cr_chips.clear();
	auto g = mainGame;
	if(!g) return;

	const SColor oro(255, 230, 184, 74);
	const SColor slate(255, 148, 162, 194);
	const SColor emerald(255, 58, 198, 142);
	const SColor indigo(255, 114, 166, 245);
	const SColor amber(255, 236, 178, 68);

	// 1. Modo de duelo (y: 124..152)
	const wchar_t* modes[] = {
		Tr(L"1v1 Single", L"1v1 Individual"),
		Tr(L"1v1 Match (Bo3)", L"1v1 Match (Bo3)"),
		Tr(L"2v2 Tag", L"2v2 Tag"),
		Tr(L"2v2 Relay", L"2v2 Relevo")
	};
	for(int i = 0; i < 4; ++i) {
		const int x0 = 194 + i * 160;
		SB.cr_chips.push_back({ g->Resize(x0, 124, x0 + 152, 152), modes[i], 0, (uint32_t)i, oro, false, SB.cr_mode == i });
	}

	// 2. Banlist selector pill (y: 178..206)
	std::wstring blName = Tr(L"Default Banlist", L"Banlist por defecto");
	if(g->cbHostLFList && SB.cr_banlist >= 0 && SB.cr_banlist < (int)g->cbHostLFList->getItemCount()) {
		const wchar_t* s = g->cbHostLFList->getItem(SB.cr_banlist);
		if(s && s[0]) blName = s;
	}
	SB.cr_chips.push_back({ g->Resize(194, 178, 830, 206), blName + L"  ▾", 1, 0, oro, false, SB.cr_banlist_open });

	// 3. Allowed Cards (cbRule: 0..4) (y: 232..258)
	const wchar_t* pools[] = { L"OCG", L"TCG", L"OCG/TCG", Tr(L"Pre-release", L"Pre-lanzam."), Tr(L"Any", L"Todas") };
	for(int i = 0; i < 5; ++i) {
		const int x0 = 194 + i * 128;
		SB.cr_chips.push_back({ g->Resize(x0, 232, x0 + 122, 258), pools[i], 2, (uint32_t)i, indigo, false, SB.cr_rule == i });
	}

	// 4. Master Rule (cbDuelRule: 4=MR5, 3=MR4, 2=MR3, 5=Speed, 6=Rush, 7=GOAT) (y: 284..310)
	struct MRDef { const wchar_t* lbl; uint32_t idx; };
	const MRDef mrs[] = { { L"MR5", 4 }, { L"MR4", 3 }, { L"MR3", 2 }, { L"Speed", 5 }, { L"Rush", 6 }, { L"GOAT", 7 } };
	for(int i = 0; i < 6; ++i) {
		const int x0 = 194 + i * 107;
		SB.cr_chips.push_back({ g->Resize(x0, 284, x0 + 101, 310), mrs[i].lbl, 3, mrs[i].idx, emerald, false, SB.cr_mr == (int)mrs[i].idx });
	}

	// 5. Starting LP (izq) & Turn Timer (der) (y: 336..362)
	const int lps[] = { 4000, 8000, 16000 };
	for(int i = 0; i < 3; ++i) {
		const int x0 = 194 + i * 96;
		SB.cr_chips.push_back({ g->Resize(x0, 336, x0 + 90, 362), std::to_wstring(lps[i]), 4, (uint32_t)lps[i], oro, false, SB.cr_lp == lps[i] });
	}
	struct TmDef { const wchar_t* lbl; uint32_t val; };
	const TmDef tms[] = { { L"180s", 180 }, { L"300s", 300 }, { L"600s", 600 }, { Tr(L"No limit", L"Sin límite"), 0 } };
	for(int i = 0; i < 4; ++i) {
		const int x0 = 510 + i * 81;
		SB.cr_chips.push_back({ g->Resize(x0, 336, x0 + 76, 362), tms[i].lbl, 5, tms[i].val, slate, false, SB.cr_time == (int)tms[i].val });
	}

	// 6. Toggles (y: 386..412)
	SB.cr_chips.push_back({ g->Resize(194, 386, 398, 412), Tr(L"TCG Rulings", L"Reglas TCG"), 6, 1, indigo, false, SB.cr_tcg_rulings });
	SB.cr_chips.push_back({ g->Resize(408, 386, 616, 412), Tr(L"Don't check deck", L"No revisar mazo"), 6, 2, amber, false, SB.cr_no_check });
	SB.cr_chips.push_back({ g->Resize(626, 386, 830, 412), Tr(L"Don't shuffle deck", L"No barajar mazo"), 6, 3, amber, false, SB.cr_no_shuffle });

	// 7. Acciones inferiores (y: 534..566)
	SB.cr_chips.push_back({ g->Resize(194, 536, 368, 564), Tr(L"Classic options...", L"Opciones clásicas..."), 7, 3, slate, false, false });
	SB.cr_chips.push_back({ g->Resize(566, 534, 672, 566), Tr(L"Cancel", L"Cancelar"), 7, 1, slate, false, false });
	SB.cr_chips.push_back({ g->Resize(682, 534, 830, 566), Tr(L"Create & Host", L"Crear sala"), 7, 2, oro, true, false });
}

void AbrirCrearSalaClasico() {
	auto g = mainGame;
	if(!g) return;
	SB.popup = SP_NONE;
	SB.cr_banlist_open = false;
	SB.cr_focus = 0;
	GUIUtils::ChangeCursor(g->device, irr::gui::ECI_NORMAL);
	g->isHostingOnline = true;
	g->btnHostConfirm->setEnabled(true);
	g->btnHostCancel->setEnabled(true);
	g->HideElement(g->wRoomListPlaceholder);
	g->stHostPort->setVisible(false);
	g->ebHostPort->setVisible(false);
	g->stHostNotes->setVisible(true);
	g->ebHostNotes->setVisible(true);
	g->ShowElement(g->wCreateHost);
}

void ConfirmarCrearSalaOnline() {
	auto g = mainGame;
	if(!g) return;
	if(!g->ebNickNameOnline || wcslen(g->ebNickNameOnline->getText()) == 0) {
		g->PopupMessage(gDataManager->GetSysString(1257), gDataManager->GetSysString(1256));
		return;
	}

	// Sincronizar todos los parametros con los controles internos que lee DuelClient::ClientEvent
	if(g->cbHostLFList && SB.cr_banlist >= 0 && SB.cr_banlist < (int)g->cbHostLFList->getItemCount())
		g->cbHostLFList->setSelected(SB.cr_banlist);
	if(g->cbRule && SB.cr_rule >= 0 && SB.cr_rule < (int)g->cbRule->getItemCount())
		g->cbRule->setSelected(SB.cr_rule);

	// Aplicar Master Rule mediante el handler nativo para actualizar duel_param, forbiddentypes y deck sizes
	if(g->cbDuelRule && SB.cr_mr >= 0 && SB.cr_mr < (int)g->cbDuelRule->getItemCount()) {
		g->cbDuelRule->setSelected(SB.cr_mr);
		irr::SEvent ev{};
		ev.EventType = irr::EET_GUI_EVENT;
		ev.GUIEvent.Caller = g->cbDuelRule;
		ev.GUIEvent.Element = nullptr;
		ev.GUIEvent.EventType = irr::gui::EGET_COMBO_BOX_CHANGED;
		g->menuHandler.OnEvent(ev);
	}

	if(g->chkTcgRulings) {
		g->chkTcgRulings->setChecked(SB.cr_tcg_rulings);
		if(SB.cr_tcg_rulings) g->duel_param |= DUEL_TCG_SEGOC_NONPUBLIC;
		else g->duel_param &= ~DUEL_TCG_SEGOC_NONPUBLIC;
	}

	int t1 = 1, t2 = 1, bo = 1;
	bool relay = false;
	if(SB.cr_mode == 1) { bo = 3; }
	else if(SB.cr_mode == 2) { t1 = 2; t2 = 2; }
	else if(SB.cr_mode == 3) { t1 = 2; t2 = 2; relay = true; }

	if(g->ebTeam1) g->ebTeam1->setText(std::to_wstring(t1).c_str());
	if(g->ebTeam2) g->ebTeam2->setText(std::to_wstring(t2).c_str());
	if(g->ebBestOf) g->ebBestOf->setText(std::to_wstring(bo).c_str());
	if(g->btnRelayMode) g->btnRelayMode->setPressed(relay);
	if(g->ebStartLP) g->ebStartLP->setText(std::to_wstring(SB.cr_lp).c_str());
	if(g->ebTimeLimit) g->ebTimeLimit->setText(std::to_wstring(SB.cr_time).c_str());
	if(g->chkNoCheckDeckContent) g->chkNoCheckDeckContent->setChecked(SB.cr_no_check);
	if(g->chkNoShuffleDeck) g->chkNoShuffleDeck->setChecked(SB.cr_no_shuffle);
	if(g->chkNoCheckDeckSize) g->chkNoCheckDeckSize->setChecked(false);
	if(g->ebServerPass) g->ebServerPass->setText(SB.cr_pass.c_str());
	if(g->ebHostNotes) {
		g->ebHostNotes->setText(SB.cr_notes.c_str());
		g->ebHostNotes->setVisible(true); // DuelClient lee notas solo si ebHostNotes->isVisible()
	}

	g->isHostingOnline = true;
	SB.popup = SP_NONE;
	SB.cr_banlist_open = false;
	SB.cr_focus = 0;
	SincronizarWidgetsServidores();
	fino::SonidoMomento("confirmar");
	ServerLobby::JoinServer(true);
}

irr::core::recti RectPopupServidor() {
	auto g = mainGame;
	if(SB.popup == SP_SERVERS) return g->Resize(112, 44, 412, 260);
	if(SB.popup == SP_BANLIST) return g->Resize(744, 90, 1010, 440);
	if(SB.popup == SP_CREATE_ROOM) return g->Resize(172, 54, 852, 586);
	return irr::core::recti(0, 0, 0, 0);
}

irr::core::recti RectSubBanlistCrear() {
	return mainGame->Resize(194, 210, 830, 470);
}

irr::core::recti RectScrollTrackLista() {
	return mainGame->Resize(1002, SB_LIST_Y0 + 2, 1012, SB_LIST_Y1 - 2);
}

void ActualizarScrollListaDesdeMouse(int my) {
	if(SB.list_max_scroll <= 0.f) return;
	const auto rTr = RectScrollTrackLista();
	const float sy0 = (float)rTr.UpperLeftCorner.Y;
	const float th = std::max(1.f, (float)rTr.getHeight());
	const float viewH = (float)(SB_LIST_Y1 - SB_LIST_Y0);
	const float totalH = viewH + SB.list_max_scroll;
	const float bh = std::max(28.f, th * (viewH / totalH));
	const float usable = std::max(1.f, th - bh);
	const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - bh * 0.5f) / usable));
	SB.list_scroll = SB.list_scroll_obj = frac * SB.list_max_scroll;
}

void ActualizarScrollPopupDesdeMouse(const irr::core::recti& R, int my) {
	if(SB.pop_max_scroll <= 0.f) return;
	const float sy0 = (float)(R.UpperLeftCorner.Y + 6);
	const float th = std::max(1.f, (float)(R.getHeight() - 12));
	const float totalH = th + SB.pop_max_scroll;
	const float bh = std::max(24.f, th * (th / totalH));
	const float usable = std::max(1.f, th - bh);
	const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - bh * 0.5f) / usable));
	SB.pop_scroll = SB.pop_scroll_obj = frac * SB.pop_max_scroll;
}

void IntentarUnirseSala(const RoomInfo* room) {
	auto g = mainGame;
	if(!g || !room) return;
	if(!g->ebNickNameOnline || wcslen(g->ebNickNameOnline->getText()) == 0) {
		g->PopupMessage(gDataManager->GetSysString(1257), gDataManager->GetSysString(1256));
		return;
	}
	fino::SonidoMomento("confirmar");
	ServerLobby::JoinRoomById(room->id, room->locked);
}

void VolverAlMenuDesdeServidores() {
	auto g = mainGame;
	if(!g) return;
	SB.popup = SP_NONE;
	SB.cr_banlist_open = false;
	SB.cr_focus = 0;
	GUIUtils::ChangeCursor(g->device, irr::gui::ECI_NORMAL);
	g->HideElement(g->wRoomListPlaceholder);
	g->ShowElement(g->wMainMenu);
}

void DibujarListaDropdownServidor(const irr::core::recti& R, int n, int sel, float dt,
								  const std::function<std::wstring(int)>& getLabel) {
	auto g = mainGame;
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;

	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(218, 16, 20, 34), SColor(238, 9, 12, 22), SColor(215, 236, 192, 82), 10.f, 1.f, 0.94f)) {
		RectV(X0, Y0, X1, Y1, SColor(250, 19, 23, 35), SColor(253, 12, 15, 24));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(200, 224, 180, 74));
	}

	const int rowH = std::max(24, g->ResizeY(28));
	const int sbPad = g->Scale(14);
	const irr::core::recti clip(R.UpperLeftCorner.X + 4, R.UpperLeftCorner.Y + 6, R.LowerRightCorner.X - sbPad, R.LowerRightCorner.Y - 6);

	const float totalH = (float)(n * rowH);
	SB.pop_max_scroll = std::max(0.f, totalH - (float)clip.getHeight());
	SB.pop_scroll_obj = std::min(std::max(SB.pop_scroll_obj, 0.f), SB.pop_max_scroll);
	if(SB.dragging_pop_scroll)
		SB.pop_scroll = SB.pop_scroll_obj;
	else
		SB.pop_scroll += (SB.pop_scroll_obj - SB.pop_scroll) * std::min(1.f, dt / 65.f);

	for(int i = 0; i < n; ++i) {
		const int y = clip.UpperLeftCorner.Y + i * rowH - (int)SB.pop_scroll;
		if(y + rowH < clip.UpperLeftCorner.Y || y > clip.LowerRightCorner.Y)
			continue;
		const irr::core::recti ir(clip.UpperLeftCorner.X, y, clip.LowerRightCorner.X, y + rowH - 2);
		const irr::core::recti visR = IntersectarRect(ir, clip);
		if(visR.getHeight() <= 0) continue;

		const float s = (float)g->driver->getScreenSize().Height / 640.f;
		const bool hov = !SB.dragging_pop_scroll && visR.isPointInside(SB.mouse);
		if(i == sel || hov) {
			const SColor top = (i == sel) ? SColor(225, 112, 92, 42) : SColor(175, 42, 50, 72);
			const SColor bot = (i == sel) ? SColor(238, 72, 58, 26) : SColor(190, 26, 32, 50);
			const SColor bdr = (i == sel) ? SColor(230, 240, 196, 82) : SColor(90, 150, 170, 204);
			if(!PillSDF((float)visR.UpperLeftCorner.X, (float)visR.UpperLeftCorner.Y, (float)visR.LowerRightCorner.X, (float)visR.LowerRightCorner.Y, top, bot, bdr, 6.f * s, std::max(1.f, s), 0.35f))
				RectV((float)visR.UpperLeftCorner.X, (float)visR.UpperLeftCorner.Y, (float)visR.LowerRightCorner.X, (float)visR.LowerRightCorner.Y, top, bot);
		}
		const std::wstring lbl = (i == sel ? L"✓  " : L"    ") + getLabel(i);
		const SColor tc = (i == sel) ? SColor(255, 255, 244, 206) : SColor(240, 232, 235, 244);
		Texto(fMini, lbl, ir, tc, false, &clip);
	}

	// Scrollbar arrastrable dentro del dropdown
	if(SB.pop_max_scroll > 0.f) {
		const float sx0 = (float)(R.LowerRightCorner.X - g->Scale(9));
		const float sx1 = (float)(R.LowerRightCorner.X - g->Scale(4));
		const float sy0 = (float)(R.UpperLeftCorner.Y + 6);
		const float sy1 = (float)(R.LowerRightCorner.Y - 6);
		const float th = sy1 - sy0;
		const float bh = std::max(24.f, th * ((float)clip.getHeight() / totalH));
		const float by = sy0 + (th - bh) * (SB.pop_scroll / SB.pop_max_scroll);
		const bool sbHov = SB.dragging_pop_scroll || (SB.mouse.X >= R.LowerRightCorner.X - sbPad && SB.mouse.X <= R.LowerRightCorner.X && SB.mouse.Y >= (int)sy0 && SB.mouse.Y <= (int)sy1);
		RectV(sx0, sy0, sx1, sy1, SColor(65, 160, 175, 205), SColor(65, 160, 175, 205));
		RectV(sx0, by, sx1, by + bh, sbHov ? SColor(245, 248, 210, 104) : SColor(210, 232, 186, 78),
			  sbHov ? SColor(245, 214, 164, 58) : SColor(210, 188, 142, 48));
	}
}

void DibujarTooltipServidor(const std::wstring& txt) {
	auto g = mainGame;
	if(!g || !fMini || txt.empty()) return;
	const int padX = g->Scale(10);
	const int padY = g->Scale(6);
	const int lineH = std::max(g->Scale(16), (int)fMini->getDimensionustring(irr::core::ustring(L"Ag")).Height + g->Scale(2));
	const int boxW = AnchoTexto(fMini, txt) + padX * 2 + g->Scale(4);
	const int boxH = lineH + padY * 2;
	const auto sz = g->driver->getScreenSize();

	int x0 = SB.mouse.X + g->Scale(12);
	int y0 = SB.mouse.Y + g->Scale(20);
	if(x0 + boxW > (int)sz.Width - g->Scale(8))
		x0 = (int)sz.Width - boxW - g->Scale(8);
	if(y0 + boxH > (int)sz.Height - g->Scale(8))
		y0 = SB.mouse.Y - boxH - g->Scale(10);
	x0 = std::max(g->Scale(8), x0);
	y0 = std::max(g->Scale(8), y0);

	const float s = (float)sz.Height / 640.f;
	const int x1 = x0 + boxW, y1 = y0 + boxH;
	if(!PanelVidrio((float)x0, (float)y0, (float)x1, (float)y1, SColor(208, 16, 20, 34), SColor(232, 9, 12, 22), SColor(205, 236, 192, 82), 8.f, 1.f, 0.92f)) {
		RectV((float)x0, (float)y0, (float)x1, (float)y1, SColor(248, 18, 22, 34), SColor(252, 11, 14, 22));
		Contorno((float)x0, (float)y0, (float)(x1 - 1), (float)(y1 - 1), 1, SColor(185, 230, 184, 74));
	}
	if(!PillSDF((float)x0 + 4.f * s, (float)y0 + 5.f * s, (float)x0 + 7.f * s, (float)y1 - 5.f * s,
				SColor(255, 240, 196, 82), SColor(255, 180, 134, 42), SColor(0, 0, 0, 0), 1.5f * s, 0.f, 0.f))
		RectV((float)x0, (float)y0, (float)(x0 + g->Scale(3)), (float)y1, SColor(255, 232, 184, 74), SColor(255, 168, 126, 38));
	Texto(fMini, txt, irr::core::recti(x0 + padX + g->Scale(3), y0 + padY, x1 - padX, y1 - padY), SColor(248, 242, 244, 252), false);
}

void DibujarModalCrearSala(float dt) {
	auto g = mainGame;
	if(!g || !fMini || !fPan) return;
	ConstruirChipsCrearSala();

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	RectV(0, 0, W, H, SColor(175, 4, 6, 12), SColor(200, 4, 6, 12));

	const auto R = RectPopupServidor();
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;
	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(212, 15, 19, 34), SColor(236, 9, 12, 22), SColor(215, 236, 192, 82), 12.f, 1.f, 0.96f)) {
		RectV(X0, Y0, X1, Y1, SColor(250, 17, 21, 33), SColor(254, 10, 13, 21));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(210, 230, 184, 74));
	}

	// Cabecera
	Texto(fPan, Tr(L"Create Online Room", L"Crear sala online"), g->Resize(194, 64, 540, 94), SColor(255, 248, 240, 214), false);
	if(g->serverChoice && g->serverChoice->getSelected() >= 0 && g->serverChoice->getSelected() < (int)ServerLobby::serversVector.size()) {
		const std::wstring srv = ServerLobby::serversVector[g->serverChoice->getSelected()].name;
		const int tw = AnchoTexto(fMini, srv);
		const auto rHdrR = g->Resize(540, 66, 830, 94);
		Texto(fMini, srv, irr::core::recti(rHdrR.LowerRightCorner.X - tw - 4, rHdrR.UpperLeftCorner.Y, rHdrR.LowerRightCorner.X, rHdrR.LowerRightCorner.Y),
			  SColor(210, 230, 186, 84), false);
	}
	const auto rLine = g->Resize(194, 98, 830, 99);
	RectH((float)rLine.UpperLeftCorner.X, (float)rLine.UpperLeftCorner.Y, (float)rLine.LowerRightCorner.X, (float)rLine.LowerRightCorner.Y,
		  SColor(115, 230, 184, 74), SColor(20, 230, 184, 74));

	const SColor lblCol(215, 172, 184, 212);
	Texto(fMini, Tr(L"DUEL MODE", L"MODO DE DUELO"), g->Resize(194, 106, 420, 122), lblCol, false);
	Texto(fMini, Tr(L"BANLIST", L"BANLIST"), g->Resize(194, 160, 420, 176), lblCol, false);
	Texto(fMini, Tr(L"ALLOWED CARDS", L"CARTAS PERMITIDAS"), g->Resize(194, 214, 460, 230), lblCol, false);
	Texto(fMini, Tr(L"MASTER RULE", L"REGLAS MAESTRAS"), g->Resize(194, 266, 460, 282), lblCol, false);
	Texto(fMini, Tr(L"STARTING LP", L"LP INICIALES"), g->Resize(194, 318, 460, 334), lblCol, false);
	Texto(fMini, Tr(L"TURN TIMER", L"TIEMPO DE TURNO"), g->Resize(510, 318, 820, 334), lblCol, false);
	Texto(fMini, Tr(L"OPTIONS", L"OPCIONES"), g->Resize(194, 368, 460, 384), lblCol, false);

	// Chips y botones del modal
	for(const auto& c : SB.cr_chips) {
		const bool hov = !SB.cr_banlist_open && c.rect.isPointInside(SB.mouse);
		PintarPillRect(c.rect, c.label, c.accent, c.primary, c.active, hov);
	}

	// Campos de texto personalizados: Notas de sala y Contraseña
	Texto(fMini, Tr(L"ROOM NOTES (OPTIONAL)", L"NOTAS DE LA SALA (OPCIONAL)"), g->Resize(194, 426, 560, 444), lblCol, false);
	Texto(fMini, Tr(L"PASSWORD (OPTIONAL)", L"CONTRASEÑA (OPCIONAL)"), g->Resize(590, 426, 830, 444), lblCol, false);

	const float sModal = H / 640.f;
	auto DibujarCampoTexto = [&](const irr::core::recti& rc, const std::wstring& val, const wchar_t* placeholder, bool focused) {
		const float cx0 = (float)rc.UpperLeftCorner.X, cy0 = (float)rc.UpperLeftCorner.Y;
		const float cx1 = (float)rc.LowerRightCorner.X, cy1 = (float)rc.LowerRightCorner.Y;
		if(!PillSDF(cx0, cy0, cx1, cy1,
					focused ? SColor(225, 24, 30, 48) : SColor(185, 16, 20, 32),
					focused ? SColor(238, 15, 19, 32) : SColor(205, 10, 13, 22),
					focused ? SColor(240, 242, 198, 84) : SColor(100, 146, 164, 198),
					8.f * sModal, std::max(1.f, (focused ? 1.3f : 1.0f) * sModal), focused ? 0.45f : 0.22f)) {
			RectV(cx0, cy0, cx1, cy1, focused ? SColor(235, 24, 29, 44) : SColor(220, 14, 17, 27),
				  focused ? SColor(240, 17, 21, 33) : SColor(230, 10, 13, 21));
			Contorno(cx0, cy0, cx1 - 1, cy1 - 1, 1, focused ? SColor(230, 232, 184, 74) : SColor(90, 165, 178, 206));
		}
		const irr::core::recti rIn(rc.UpperLeftCorner.X + g->Scale(8), rc.UpperLeftCorner.Y, rc.LowerRightCorner.X - g->Scale(8), rc.LowerRightCorner.Y);
		const bool caret = focused && (((int)(reloj / 500.f)) % 2 == 0);
		if(val.empty() && !focused) {
			Texto(fMini, placeholder, rIn, SColor(135, 162, 176, 202), false, &rIn);
		} else {
			Texto(fMini, val + (caret ? L"|" : L""), rIn, SColor(250, 244, 246, 255), false, &rIn);
		}
	};
	DibujarCampoTexto(g->Resize(194, 446, 576, 476), SB.cr_notes, Tr(L"e.g. Fun decks, no meta...", L"ej. Mazos fun, sin meta..."), SB.cr_focus == 1);
	DibujarCampoTexto(g->Resize(590, 446, 830, 476), SB.cr_pass, Tr(L"Leave empty for public", L"Vacío para sala pública"), SB.cr_focus == 2);

	const auto rFoot = g->Resize(194, 520, 830, 521);
	RectH((float)rFoot.UpperLeftCorner.X, (float)rFoot.UpperLeftCorner.Y, (float)rFoot.LowerRightCorner.X, (float)rFoot.LowerRightCorner.Y,
		  SColor(65, 180, 190, 215), SColor(20, 180, 190, 215));

	// Sub-dropdown de Banlist si esta abierto
	if(SB.cr_banlist_open && g->cbHostLFList) {
		const int n = (int)g->cbHostLFList->getItemCount();
		DibujarListaDropdownServidor(RectSubBanlistCrear(), n, SB.cr_banlist, dt, [&](int i) -> std::wstring {
			const wchar_t* s = g->cbHostLFList->getItem(i);
			return s ? std::wstring(s) : L"";
		});
	}
}

} // namespace

void DrawServerBrowser() {
	auto g = mainGame;
	SincronizarWidgetsServidores();
	if(!ServidorActivo())
		return;

	TexturasHUD();
	FuentesHUD();
	FuentesPanel();
	ConstruirBotonesServidores();
	ReconstruirListaSalas();

	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;

	const bool modalBloq = (SB.popup != SP_NONE) || (g->wRoomPassword && g->wRoomPassword->isVisible()) ||
						   (g->wMessage && g->wMessage->isVisible()) || (g->gSettings.window && g->gSettings.window->isVisible());

	// 1. Fondo midnight-obsidian consistente con Deck Builder (deja respirar el fondo bajo el vidrio)
	const bool conBlur = shaders::HasBackdropBlur();
	RectV(0, 0, W, H, conBlur ? SColor(158, 10, 14, 24) : SColor(246, 11, 14, 23),
		  conBlur ? SColor(188, 6, 8, 16) : SColor(252, 6, 8, 14));
	Brillo({ W * 0.5f, 0.f }, W * 0.55f, SColor(24, 232, 184, 72));

	// 2. PANEL DE SALAS PRIMERO (y: 100..580) para que las barras superior/filtros/inferior
	//    actuen como mascaras limpias y ninguna tarjeta sobresalga al hacer scroll.
	const auto rList = g->Resize(10, 100, 1014, 580);
	if(!PanelVidrio((float)rList.UpperLeftCorner.X, (float)rList.UpperLeftCorner.Y, (float)rList.LowerRightCorner.X, (float)rList.LowerRightCorner.Y,
					SColor(160, 12, 16, 28), SColor(188, 8, 11, 19), SColor(90, 204, 172, 96), 10.f, 1.f, 0.65f))
		RectV((float)rList.UpperLeftCorner.X, (float)rList.UpperLeftCorner.Y, (float)rList.LowerRightCorner.X, (float)rList.LowerRightCorner.Y,
			  SColor(215, 12, 15, 24), SColor(228, 8, 10, 17));

	const bool refreshing = ServerLobby::is_refreshing.load();
	if(refreshing) {
		if(fPan)
			Texto(fPan, Tr(L"Fetching rooms from server...", L"Cargando salas del servidor..."), rList, SColor(220, 232, 206, 138), true);
	} else if(SB.filtered.empty()) {
		if(fPan)
			Texto(fPan, Tr(L"No rooms match your filters", L"Ninguna sala coincide con tus filtros"), rList, SColor(180, 182, 192, 212), true);
	} else {
		const float totalH = (float)(SB.filtered.size() * SB_ROW_STRIDE);
		const float viewH = (float)(SB_LIST_Y1 - SB_LIST_Y0);
		SB.list_max_scroll = std::max(0.f, totalH - viewH);
		SB.list_scroll_obj = std::min(std::max(SB.list_scroll_obj, 0.f), SB.list_max_scroll);
		if(SB.dragging_list_scroll)
			SB.list_scroll = SB.list_scroll_obj;
		else
			SB.list_scroll += (SB.list_scroll_obj - SB.list_scroll) * std::min(1.f, dt / 65.f);

		const irr::core::recti clip = g->Resize(SB_LIST_X0 - 2, SB_LIST_Y0, SB_LIST_X1 + 2, SB_LIST_Y1);
		const int firstIdx = std::max(0, (int)(SB.list_scroll / SB_ROW_STRIDE) - 1);
		const int lastIdx = std::min((int)SB.filtered.size() - 1, firstIdx + 10);

		const SColor cOpen(255, 58, 198, 142);
		const SColor cDuel(255, 114, 166, 245);
		const SColor cCust(255, 236, 178, 68);
		const SColor oro(255, 230, 184, 74);
		const SColor playerAccent(255, 245, 204, 102);
		const SColor vsMuted(195, 148, 160, 188);

		for(int i = firstIdx; i <= lastIdx; ++i) {
			const auto& fr = SB.filtered[i];
			const int vy = SB_LIST_Y0 + i * SB_ROW_STRIDE - (int)SB.list_scroll;
			const auto rowR = g->Resize(SB_LIST_X0, vy, SB_LIST_X1, vy + SB_ROW_H);
			if(rowR.LowerRightCorner.Y <= clip.UpperLeftCorner.Y || rowR.UpperLeftCorner.Y >= clip.LowerRightCorner.Y)
				continue;

			const float s = H / 640.f;
			const bool sel = (fr.room->id == SB.selected_room_id);
			const bool hov = !modalBloq && !SB.dragging_list_scroll && rowR.isPointInside(SB.mouse) && clip.isPointInside(SB.mouse);
			const SColor accent = fr.room->started ? cDuel : (fr.is_custom ? cCust : cOpen);

			const float x0 = (float)rowR.UpperLeftCorner.X, y0 = (float)rowR.UpperLeftCorner.Y;
			const float x1 = (float)rowR.LowerRightCorner.X, y1 = (float)rowR.LowerRightCorner.Y;
			const SColor cardTop = sel ? SColor(218, 30, 38, 58) : (hov ? SColor(200, 26, 33, 50) : SColor(156, 17, 22, 35));
			const SColor cardBot = sel ? SColor(232, 19, 25, 40) : (hov ? SColor(218, 17, 22, 36) : SColor(180, 11, 15, 25));
			const SColor cardBdr = sel ? SColor(225, 240, 196, 82) : (hov ? SColor(175, accent.getRed(), accent.getGreen(), accent.getBlue()) : SColor(68, 134, 152, 186));
			if(!PillSDF(x0, y0, x1, y1, cardTop, cardBot, cardBdr, 9.f * s, std::max(1.f, s), sel ? 0.42f : (hov ? 0.34f : 0.18f))) {
				RectV(x0, y0, x1, y1, cardTop, cardBot);
				Contorno(x0, y0, x1 - 1, y1 - 1, 1, cardBdr);
			}
			// Franja lateral redondeada de estado
			if(!PillSDF(x0 + 3.5f * s, y0 + 6.f * s, x0 + 7.f * s, y1 - 6.f * s, accent, Oscuro(accent, 0.70f), SColor(0, 0, 0, 0), 1.8f * s, 0.f, 0.f))
				RectV(x0, y0, x0 + g->Scale(4.f), y1, accent, Oscuro(accent, 0.65f));

			// Badge redondeado de estado (OPEN / DUEL) + Lock
			const auto rBadge = g->Resize(SB_LIST_X0 + 13, vy + 8, SB_LIST_X0 + 81, vy + 28);
			if(!PillSDF((float)rBadge.UpperLeftCorner.X, (float)rBadge.UpperLeftCorner.Y, (float)rBadge.LowerRightCorner.X, (float)rBadge.LowerRightCorner.Y,
						SColor(215, (irr::u32)(22 + accent.getRed() * 0.28f), (irr::u32)(24 + accent.getGreen() * 0.28f), (irr::u32)(32 + accent.getBlue() * 0.28f)),
						SColor(225, 14, 17, 26), SColor(185, accent.getRed(), accent.getGreen(), accent.getBlue()), 6.f * s, std::max(1.f, s), 0.32f)) {
				RectV((float)rBadge.UpperLeftCorner.X, (float)rBadge.UpperLeftCorner.Y, (float)rBadge.LowerRightCorner.X, (float)rBadge.LowerRightCorner.Y,
					  SColor(210, (irr::u32)(accent.getRed() * 0.25f), (irr::u32)(accent.getGreen() * 0.25f), (irr::u32)(accent.getBlue() * 0.25f)),
					  SColor(210, 14, 17, 26));
				Contorno((float)rBadge.UpperLeftCorner.X, (float)rBadge.UpperLeftCorner.Y, (float)rBadge.LowerRightCorner.X - 1, (float)rBadge.LowerRightCorner.Y - 1, 1,
						 SColor(150, accent.getRed(), accent.getGreen(), accent.getBlue()));
			}
			if(fMini) {
				const std::wstring stTxt = fr.room->started ? Tr(L"DUEL", L"DUELO") : Tr(L"OPEN", L"ABIERTA");
				Texto(fMini, stTxt, rBadge, accent, true, &clip);
				if(fr.room->locked)
					Texto(fMini, Tr(L"LOCKED", L"CLAVE"), g->Resize(SB_LIST_X0 + 12, vy + 30, SB_LIST_X0 + 80, vy + 46), SColor(235, 240, 184, 72), true, &clip);
			}

			// Jugadores destacados en color accent + separador "vs" suave
			const auto rPl = g->Resize(SB_LIST_X0 + 92, vy + 5, SB_LIST_X0 + 482, vy + 27);
			const auto rPlClip = IntersectarRect(rPl, clip);
			if(fPan && rPlClip.getHeight() > 0) {
				if(fr.room->players.empty()) {
					Texto(fPan, Tr(L"(Waiting for players)", L"(Esperando jugadores)"), rPl, SColor(185, 172, 182, 206), false, &rPlClip);
				} else {
					int curX = rPl.UpperLeftCorner.X;
					const std::wstring vsStr = L"  vs  ";
					const int vsW = AnchoTexto(fMini ? fMini : fPan, vsStr);
					for(size_t pi = 0; pi < fr.room->players.size() && curX < rPl.LowerRightCorner.X; ++pi) {
						if(pi > 0) {
							irr::core::recti rVs(curX, rPl.UpperLeftCorner.Y, std::min(curX + vsW + g->Scale(2), rPl.LowerRightCorner.X), rPl.LowerRightCorner.Y);
							Texto(fMini ? fMini : fPan, vsStr, rVs, vsMuted, false, &rPlClip);
							curX += vsW;
						}
						if(curX >= rPl.LowerRightCorner.X) break;
						const std::wstring& pname = fr.room->players[pi];
						const int pw = AnchoTexto(fPan, pname);
						irr::core::recti rName(curX, rPl.UpperLeftCorner.Y, std::min(curX + pw + g->Scale(4), rPl.LowerRightCorner.X), rPl.LowerRightCorner.Y);
						Texto(fPan, pname, rName, playerAccent, false, &rPlClip);
						curX += pw;
					}
				}
			}

			// Notas / Configuracion de sala
			const auto rDesc = g->Resize(SB_LIST_X0 + 92, vy + 28, SB_LIST_X0 + 482, vy + 47);
			const auto rDescClip = IntersectarRect(rDesc, clip);
			if(fMini && rDescClip.getHeight() > 0) {
				const std::wstring desc = fr.room->description.empty()
					? epro::format(L"{} LP  ·  {} {}  ·  {}s", fr.room->info.start_lp, fr.room->info.start_hand, Tr(L"hand", L"mano"), fr.room->info.time_limit)
					: fr.room->description;
				Texto(fMini, desc, rDesc, SColor(195, 174, 184, 206), false, &rDescClip);
			}

			// Pildoras redondeadas de formato (Modo / MR / Banlist)
			if(fMini) {
				auto PillMeta = [&](int xStart, int xEnd, int yOff, const std::wstring& t, SColor col) {
					const auto rp = g->Resize(xStart, vy + yOff, xEnd, vy + yOff + 19);
					const auto rpClip = IntersectarRect(rp, clip);
					if(!PillSDF((float)rp.UpperLeftCorner.X, (float)rp.UpperLeftCorner.Y, (float)rp.LowerRightCorner.X, (float)rp.LowerRightCorner.Y,
								SColor(170, 22, 27, 42), SColor(190, 13, 17, 28),
								SColor(110, col.getRed(), col.getGreen(), col.getBlue()), 6.f * s, std::max(1.f, s), 0.22f)) {
						RectV((float)rp.UpperLeftCorner.X, (float)rp.UpperLeftCorner.Y, (float)rp.LowerRightCorner.X, (float)rp.LowerRightCorner.Y,
							  SColor(185, 22, 26, 38), SColor(185, 14, 17, 26));
						Contorno((float)rp.UpperLeftCorner.X, (float)rp.UpperLeftCorner.Y, (float)rp.LowerRightCorner.X - 1, (float)rp.LowerRightCorner.Y - 1, 1,
								 SColor(85, col.getRed(), col.getGreen(), col.getBlue()));
					}
					if(rpClip.getHeight() > 0)
						Texto(fMini, t, rp, col, true, &rpClip);
				};
				PillMeta(508, 616, 6, fr.mode_str, SColor(235, 218, 224, 240));
				PillMeta(622, 698, 6, fr.rule_str, fr.is_custom ? cCust : SColor(235, 152, 202, 248));
				PillMeta(704, 874, 6, fr.banlist, SColor(235, 232, 198, 112));
				const auto poolView = gDataManager->GetSysString(fr.room->info.rule + 1900);
				const std::wstring poolStr(poolView.data(), poolView.size());
				Texto(fMini, poolStr, g->Resize(510, vy + 29, 874, vy + 47), SColor(175, 168, 178, 202), false, &clip);
			}

			// Boton directo Join / Spectate en la fila (clipado al contenedor)
			const auto rAct = g->Resize(886, vy + 12, 988, vy + 40);
			const bool actHov = !modalBloq && !SB.dragging_list_scroll && rAct.isPointInside(SB.mouse) && clip.isPointInside(SB.mouse);
			PintarPillRect(rAct, fr.room->started ? Tr(L"Spectate", L"Espectear") : Tr(L"Join", L"Unirse"),
						   fr.room->started ? cDuel : oro, !fr.room->started && (hov || sel), false, actHov);
		}

		// Scrollbar interactivo y arrastrable (x: 1002..1011)
		if(SB.list_max_scroll > 0.f) {
			const auto rTr = RectScrollTrackLista();
			const bool sbHov = SB.dragging_list_scroll || (!modalBloq && rTr.isPointInside(SB.mouse));
			const float cx = (float)(rTr.UpperLeftCorner.X + rTr.LowerRightCorner.X) * 0.5f;
			const float halfW = sbHov ? g->Scale(3.f) : g->Scale(2.f);
			const float sy0 = (float)rTr.UpperLeftCorner.Y, sy1 = (float)rTr.LowerRightCorner.Y;
			const float th = sy1 - sy0;
			const float bh = std::max(28.f, th * (viewH / totalH));
			const float by = sy0 + (th - bh) * (SB.list_scroll / SB.list_max_scroll);
			RectV(cx - halfW, sy0, cx + halfW, sy1, SColor(sbHov ? 85 : 55, 160, 175, 205), SColor(sbHov ? 85 : 55, 160, 175, 205));
			RectV(cx - halfW, by, cx + halfW, by + bh,
				  sbHov ? SColor(245, 250, 214, 108) : SColor(215, 232, 186, 78),
				  sbHov ? SColor(245, 218, 168, 62) : SColor(215, 188, 142, 48));
		}
	}

	// 3. Mascaras superior (0..100) e inferior (580..640) con vidrio esmerilado para clipping perfecto de la lista
	const auto rMaskTop = g->Resize(0, 0, 1024, 100);
	if(!PanelVidrio(0, 0, W, (float)rMaskTop.LowerRightCorner.Y, SColor(168, 10, 14, 24), SColor(178, 8, 11, 19), SColor(0, 0, 0, 0), 0.f, 1.f, 0.f))
		RectV(0, 0, W, (float)rMaskTop.LowerRightCorner.Y, SColor(255, 11, 14, 23), SColor(255, 9, 12, 20));
	const auto rMaskBot = g->Resize(0, 580, 1024, 640);
	if(!PanelVidrio(0, (float)rMaskBot.UpperLeftCorner.Y, W, H, SColor(178, 8, 10, 17), SColor(192, 6, 8, 14), SColor(0, 0, 0, 0), 0.f, 1.f, 0.f))
		RectV(0, (float)rMaskBot.UpperLeftCorner.Y, W, H, SColor(255, 8, 10, 17), SColor(255, 6, 8, 14));

	// Marco limpio del panel de lista encima de las tarjetas (solo en fallback; PanelVidrio ya traza borde SDF)
	if(!conBlur)
		Contorno((float)rList.UpperLeftCorner.X, (float)rList.UpperLeftCorner.Y, (float)rList.LowerRightCorner.X - 1, (float)rList.LowerRightCorner.Y - 1, 1, SColor(70, 190, 165, 98));

	// 4. Barra superior (y: 0..48)
	const auto rTop = g->Resize(0, 0, 1024, 48);
	if(!PanelVidrio(0, 0, W, (float)rTop.LowerRightCorner.Y, SColor(186, 15, 18, 30), SColor(208, 11, 13, 22), SColor(0, 0, 0, 0), 0.f, 1.f, 0.72f))
		RectV(0, 0, W, (float)rTop.LowerRightCorner.Y, SColor(252, 15, 18, 28), SColor(252, 11, 13, 21));
	RectH(0, (float)rTop.LowerRightCorner.Y - 1, W, (float)rTop.LowerRightCorner.Y, SColor(90, 224, 180, 74), SColor(35, 224, 180, 74));

	// Etiqueta y marco del Nickname
	if(fMini)
		Texto(fMini, Tr(L"Nickname", L"Nombre"), g->Resize(540, 10, 608, 38), SColor(200, 185, 194, 214), false);

	// 5. Contenedor de la barra de filtros (y: 54..94)
	const auto rFilt = g->Resize(10, 54, 1014, 94);
	if(!PanelVidrio((float)rFilt.UpperLeftCorner.X, (float)rFilt.UpperLeftCorner.Y, (float)rFilt.LowerRightCorner.X, (float)rFilt.LowerRightCorner.Y,
					SColor(174, 16, 20, 34), SColor(198, 11, 14, 24), SColor(82, 174, 188, 218), 8.f, 1.f, 0.75f)) {
		RectV((float)rFilt.UpperLeftCorner.X, (float)rFilt.UpperLeftCorner.Y, (float)rFilt.LowerRightCorner.X, (float)rFilt.LowerRightCorner.Y,
			  SColor(235, 16, 20, 32), SColor(242, 11, 14, 22));
		Contorno((float)rFilt.UpperLeftCorner.X, (float)rFilt.UpperLeftCorner.Y, (float)rFilt.LowerRightCorner.X - 1, (float)rFilt.LowerRightCorner.Y - 1, 1, SColor(65, 170, 182, 212));
	}

	if(!modalBloq) {
		const float s = H / 640.f;
		const auto rn = g->Resize(611, 11, 773, 37);
		if(!PillSDF((float)rn.UpperLeftCorner.X, (float)rn.UpperLeftCorner.Y, (float)rn.LowerRightCorner.X, (float)rn.LowerRightCorner.Y,
					SColor(0, 0, 0, 0), SColor(0, 0, 0, 0), SColor(145, 236, 192, 82), 6.f * s, std::max(1.f, s), 0.15f))
			Contorno((float)rn.UpperLeftCorner.X, (float)rn.UpperLeftCorner.Y, (float)rn.LowerRightCorner.X - 1, (float)rn.LowerRightCorner.Y - 1, 1, SColor(115, 224, 180, 74));
		const auto rs = g->Resize(15, 61, 245, 87);
		if(!PillSDF((float)rs.UpperLeftCorner.X, (float)rs.UpperLeftCorner.Y, (float)rs.LowerRightCorner.X, (float)rs.LowerRightCorner.Y,
					SColor(0, 0, 0, 0), SColor(0, 0, 0, 0), SColor(165, 236, 192, 82), 6.f * s, std::max(1.f, s), 0.15f))
			Contorno((float)rs.UpperLeftCorner.X, (float)rs.UpperLeftCorner.Y, (float)rs.LowerRightCorner.X - 1, (float)rs.LowerRightCorner.Y - 1, 1, SColor(145, 224, 180, 74));
	}

	// Botones de barra superior y filtros
	for(const auto& b : SB.botones)
		PintarPillRect(b.rect, b.label, b.accent, b.primary, b.active, !modalBloq && !SB.dragging_list_scroll && b.rect.isPointInside(SB.mouse));

	// 6. Barra inferior de estado y accion (y: 586..632)
	const auto rBot = g->Resize(10, 586, 1014, 632);
	if(!PanelVidrio((float)rBot.UpperLeftCorner.X, (float)rBot.UpperLeftCorner.Y, (float)rBot.LowerRightCorner.X, (float)rBot.LowerRightCorner.Y,
					SColor(178, 15, 18, 30), SColor(204, 10, 12, 21), SColor(84, 194, 170, 102), 8.f, 1.f, 0.72f)) {
		RectV((float)rBot.UpperLeftCorner.X, (float)rBot.UpperLeftCorner.Y, (float)rBot.LowerRightCorner.X, (float)rBot.LowerRightCorner.Y,
			  SColor(240, 15, 18, 28), SColor(248, 10, 12, 20));
		Contorno((float)rBot.UpperLeftCorner.X, (float)rBot.UpperLeftCorner.Y, (float)rBot.LowerRightCorner.X - 1, (float)rBot.LowerRightCorner.Y - 1, 1, SColor(65, 180, 160, 96));
	}

	if(fMini) {
		const std::wstring stats = epro::format(Tr(L"{} open  ·  {} in duel  ·  {} shown  (double-click to join/spectate)",
												   L"{} abiertas  ·  {} en duelo  ·  {} mostradas  (doble clic para entrar)"),
												SB.count_open, SB.count_duel, SB.filtered.size());
		Texto(fMini, stats, g->Resize(22, 586, 760, 632), SColor(200, 184, 194, 214), false);
	}
	const RoomInfo* selRoom = nullptr;
	for(const auto& fr : SB.filtered) {
		if(fr.room->id == SB.selected_room_id) { selRoom = fr.room; break; }
	}
	if(selRoom) {
		const auto rGo = g->Resize(864, 594, 1004, 624);
		PintarPillRect(rGo, selRoom->started ? Tr(L"Spectate Room", L"Espectear sala") : Tr(L"Join Room", L"Entrar a sala"),
					   selRoom->started ? SColor(255, 114, 166, 245) : SColor(255, 230, 184, 74), !selRoom->started, false,
					   !modalBloq && rGo.isPointInside(SB.mouse));
	}
}

void DrawServerOverlay() {
	auto g = mainGame;
	if(!ServidorActivo() || !fMini)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);

	if(SB.popup == SP_CREATE_ROOM) {
		DibujarModalCrearSala(dt);
		return;
	}

	if(SB.popup == SP_SERVERS) {
		const int n = (int)ServerLobby::serversVector.size();
		const int sel = g->serverChoice ? g->serverChoice->getSelected() : -1;
		DibujarListaDropdownServidor(RectPopupServidor(), n, sel, dt, [&](int i) -> std::wstring {
			return ServerLobby::serversVector[i].name;
		});
		return;
	}

	if(SB.popup == SP_BANLIST && g->cbFilterBanlist) {
		const int n = (int)g->cbFilterBanlist->getItemCount();
		const int sel = g->cbFilterBanlist->getSelected();
		DibujarListaDropdownServidor(RectPopupServidor(), n, sel, dt, [&](int i) -> std::wstring {
			const wchar_t* s = g->cbFilterBanlist->getItem(i);
			return (i == 0) ? Tr(L"All Banlists", L"Todas las Banlists") : std::wstring(s ? s : L"");
		});
		return;
	}

	// Tooltips explicativos al pasar el mouse sobre botones y filtros
	const bool extModal = (g->wRoomPassword && g->wRoomPassword->isVisible()) ||
						  (g->wMessage && g->wMessage->isVisible()) || (g->gSettings.window && g->gSettings.window->isVisible());
	if(!extModal && !SB.dragging_list_scroll) {
		for(const auto& b : SB.botones) {
			if(!b.tooltip.empty() && b.rect.isPointInside(SB.mouse)) {
				DibujarTooltipServidor(b.tooltip);
				break;
			}
		}
	}
}

bool ServerEvent(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!ServidorActivo())
		return false;

	// Teclado en modal Crear Sala y tecla Escape
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT && ev.KeyInput.PressedDown) {
		if(ev.KeyInput.Key == irr::KEY_ESCAPE) {
			if(SB.popup == SP_CREATE_ROOM && SB.cr_banlist_open) {
				SB.cr_banlist_open = false;
				return true;
			}
			if(SB.popup != SP_NONE) {
				SB.popup = SP_NONE;
				SB.cr_focus = 0;
				SincronizarWidgetsServidores();
				return true;
			}
			if(g->wRoomPassword && g->wRoomPassword->isVisible()) {
				g->wRoomPassword->setVisible(false);
				return true;
			}
			VolverAlMenuDesdeServidores();
			return true;
		}

		if(SB.popup == SP_CREATE_ROOM && !SB.cr_banlist_open) {
			if(ev.KeyInput.Key == irr::KEY_TAB) {
				SB.cr_focus = (SB.cr_focus == 1) ? 2 : 1;
				return true;
			}
			if(ev.KeyInput.Key == irr::KEY_RETURN) {
				ConfirmarCrearSalaOnline();
				return true;
			}
			if(SB.cr_focus == 1 || SB.cr_focus == 2) {
				auto& target = (SB.cr_focus == 1) ? SB.cr_notes : SB.cr_pass;
				const size_t maxLen = (SB.cr_focus == 1) ? 120 : 19;
				if(ev.KeyInput.Key == irr::KEY_BACK) {
					if(!target.empty()) target.pop_back();
					return true;
				}
				if(!ev.KeyInput.Control && ev.KeyInput.Char >= 32 && ev.KeyInput.Char != 127) {
					if(target.size() < maxLen) target.push_back(ev.KeyInput.Char);
					return true;
				}
				return true;
			}
		}
	}

	if(g->wRoomPassword && g->wRoomPassword->isVisible())
		return false;
	if(g->wMessage && g->wMessage->isVisible())
		return false;
	if(g->gSettings.window && g->gSettings.window->isVisible())
		return false;

	if(ev.EventType == irr::EET_MOUSE_INPUT_EVENT) {
		SB.mouse.set(ev.MouseInput.X, ev.MouseInput.Y);

		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP) {
			if(SB.dragging_list_scroll || SB.dragging_pop_scroll) {
				SB.dragging_list_scroll = false;
				SB.dragging_pop_scroll = false;
				return true;
			}
		}

		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			if(SB.dragging_list_scroll) {
				if(!ev.MouseInput.isLeftPressed()) {
					SB.dragging_list_scroll = false;
				} else {
					ActualizarScrollListaDesdeMouse(SB.mouse.Y);
					return true;
				}
			}
			if(SB.dragging_pop_scroll) {
				if(!ev.MouseInput.isLeftPressed()) {
					SB.dragging_pop_scroll = false;
				} else {
					const auto R = (SB.popup == SP_CREATE_ROOM && SB.cr_banlist_open) ? RectSubBanlistCrear() : RectPopupServidor();
					ActualizarScrollPopupDesdeMouse(R, SB.mouse.Y);
					return true;
				}
			}
		}

		if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
			const float delta = ev.MouseInput.Wheel;
			if(SB.popup == SP_CREATE_ROOM) {
				if(SB.cr_banlist_open)
					SB.pop_scroll_obj = std::min(std::max(SB.pop_scroll_obj - delta * 72.f, 0.f), SB.pop_max_scroll);
				return true;
			}
			if(SB.popup != SP_NONE) {
				SB.pop_scroll_obj = std::min(std::max(SB.pop_scroll_obj - delta * 72.f, 0.f), SB.pop_max_scroll);
				return true;
			}
			if(g->Resize(10, 100, 1014, 580).isPointInside(SB.mouse)) {
				SB.list_scroll_obj = std::min(std::max(SB.list_scroll_obj - delta * (float)SB_ROW_STRIDE * 1.6f, 0.f), SB.list_max_scroll);
				return true;
			}
			return false;
		}

		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
			// 1. Modal moderno de Crear Sala
			if(SB.popup == SP_CREATE_ROOM) {
				if(SB.cr_banlist_open) {
					const auto R = RectSubBanlistCrear();
					if(!R.isPointInside(SB.mouse)) {
						SB.cr_banlist_open = false;
						return true;
					}
					if(SB.pop_max_scroll > 0.f && SB.mouse.X >= R.LowerRightCorner.X - g->Scale(14)) {
						SB.dragging_pop_scroll = true;
						ActualizarScrollPopupDesdeMouse(R, SB.mouse.Y);
						return true;
					}
					const int rowH = std::max(24, g->ResizeY(28));
					const int idx = (SB.mouse.Y - (R.UpperLeftCorner.Y + 6) + (int)SB.pop_scroll) / rowH;
					if(g->cbHostLFList && idx >= 0 && idx < (int)g->cbHostLFList->getItemCount()) {
						SB.cr_banlist = idx;
						SonidoMomento("clic");
					}
					SB.cr_banlist_open = false;
					return true;
				}

				const auto R = RectPopupServidor();
				if(!R.isPointInside(SB.mouse)) {
					SB.popup = SP_NONE;
					SB.cr_focus = 0;
					SincronizarWidgetsServidores();
					return true;
				}

				// Campos de texto Notes / Password
				if(g->Resize(194, 446, 576, 476).isPointInside(SB.mouse)) {
					SB.cr_focus = 1;
					return true;
				}
				if(g->Resize(590, 446, 830, 476).isPointInside(SB.mouse)) {
					SB.cr_focus = 2;
					return true;
				}
				SB.cr_focus = 0;

				ConstruirChipsCrearSala();
				for(const auto& c : SB.cr_chips) {
					if(!c.rect.isPointInside(SB.mouse)) continue;
					SonidoMomento("clic");
					if(c.kind == 0) SB.cr_mode = (int)c.val;
					else if(c.kind == 1) { SB.cr_banlist_open = true; SB.pop_scroll = SB.pop_scroll_obj = 0.f; }
					else if(c.kind == 2) SB.cr_rule = (int)c.val;
					else if(c.kind == 3) {
						SB.cr_mr = (int)c.val;
						if(SB.cr_mr == 7) SB.cr_tcg_rulings = true;
						else if(SB.cr_mr == 5) SB.cr_lp = 4000;
					}
					else if(c.kind == 4) SB.cr_lp = (int)c.val;
					else if(c.kind == 5) SB.cr_time = (int)c.val;
					else if(c.kind == 6) {
						if(c.val == 1) SB.cr_tcg_rulings = !SB.cr_tcg_rulings;
						else if(c.val == 2) SB.cr_no_check = !SB.cr_no_check;
						else if(c.val == 3) SB.cr_no_shuffle = !SB.cr_no_shuffle;
					}
					else if(c.kind == 7) {
						if(c.val == 1) { SB.popup = SP_NONE; SincronizarWidgetsServidores(); }
						else if(c.val == 2) { ConfirmarCrearSalaOnline(); }
						else if(c.val == 3) { AbrirCrearSalaClasico(); }
					}
					return true;
				}
				return true;
			}

			// 2. Dropdown flotante abierto (Servidores / Banlist)
			if(SB.popup != SP_NONE) {
				const auto R = RectPopupServidor();
				if(!R.isPointInside(SB.mouse)) {
					SB.popup = SP_NONE;
					SincronizarWidgetsServidores();
					return true;
				}
				if(SB.pop_max_scroll > 0.f && SB.mouse.X >= R.LowerRightCorner.X - g->Scale(14)) {
					SB.dragging_pop_scroll = true;
					ActualizarScrollPopupDesdeMouse(R, SB.mouse.Y);
					return true;
				}
				const int rowH = std::max(24, g->ResizeY(28));
				const int idx = (SB.mouse.Y - (R.UpperLeftCorner.Y + 6) + (int)SB.pop_scroll) / rowH;
				if(SB.popup == SP_SERVERS) {
					if(idx >= 0 && idx < (int)ServerLobby::serversVector.size() && g->serverChoice) {
						g->serverChoice->setSelected(idx);
						gGameConfig->lastServer = ServerLobby::serversVector[idx].name;
						SB.selected_room_id = 0;
						SB.list_scroll = SB.list_scroll_obj = 0.f;
						ServerLobby::RefreshRooms();
					}
				} else if(SB.popup == SP_BANLIST && g->cbFilterBanlist) {
					if(idx >= 0 && idx < (int)g->cbFilterBanlist->getItemCount()) {
						g->cbFilterBanlist->setSelected(idx);
						SB.list_scroll = SB.list_scroll_obj = 0.f;
					}
				}
				SB.popup = SP_NONE;
				SincronizarWidgetsServidores();
				return true;
			}

			// 3. Scrollbar de la lista de salas (clic / arrastre directo)
			if(SB.list_max_scroll > 0.f && RectScrollTrackLista().isPointInside(SB.mouse)) {
				SB.dragging_list_scroll = true;
				ActualizarScrollListaDesdeMouse(SB.mouse.Y);
				return true;
			}

			// 4. Botones de barra superior y filtros
			for(const auto& b : SB.botones) {
				if(!b.rect.isPointInside(SB.mouse))
					continue;
				SonidoMomento("clic");
				if(b.kind == 0) {
					if(b.id == 1) { VolverAlMenuDesdeServidores(); return true; }
					if(b.id == 2) { SB.popup = SP_SERVERS; SB.pop_scroll = SB.pop_scroll_obj = 0.f; SincronizarWidgetsServidores(); return true; }
					if(b.id == 3) { ServerLobby::RefreshRooms(); return true; }
					if(b.id == 4) {
						InicializarEstadoCrearSala();
						SB.popup = SP_CREATE_ROOM;
						SincronizarWidgetsServidores();
						return true;
					}
				} else if(b.kind == 1) {
					if(b.id == 1) SB.show_open = !SB.show_open;
					else if(b.id == 2) {
						SB.show_started = !SB.show_started;
						if(g->chkShowActiveRooms) g->chkShowActiveRooms->setChecked(SB.show_started);
					} else if(b.id == 3) {
						SB.show_locked = !SB.show_locked;
						if(g->chkShowPassword) g->chkShowPassword->setChecked(SB.show_locked);
					}
					SB.list_scroll = SB.list_scroll_obj = 0.f;
					return true;
				} else if(b.kind == 2) {
					SB.rule_filter = (int)b.id;
					if(g->cbFilterRule) g->cbFilterRule->setSelected(SB.rule_filter);
					SB.list_scroll = SB.list_scroll_obj = 0.f;
					return true;
				} else if(b.kind == 3) {
					if(b.id == 1) {
						if(g->ebRoomName) g->ebRoomName->setText(L"");
						SB.list_scroll = SB.list_scroll_obj = 0.f;
					} else if(b.id == 2) {
						SB.popup = SP_BANLIST;
						SB.pop_scroll = SB.pop_scroll_obj = 0.f;
						SincronizarWidgetsServidores();
					}
					return true;
				}
			}

			// 5. Boton inferior Join/Spectate
			if(SB.selected_room_id && g->Resize(864, 594, 1004, 624).isPointInside(SB.mouse)) {
				for(const auto& fr : SB.filtered) {
					if(fr.room->id == SB.selected_room_id) {
						IntentarUnirseSala(fr.room);
						return true;
					}
				}
			}

			// 6. Clic en una fila de sala (boton directo Join/Spectate o seleccion + doble clic)
			const irr::core::recti clip = g->Resize(SB_LIST_X0 - 2, SB_LIST_Y0, SB_LIST_X1 + 2, SB_LIST_Y1);
			if(clip.isPointInside(SB.mouse) && !ServerLobby::is_refreshing.load()) {
				const auto rel = g->Resize(SB.mouse.X, SB.mouse.Y, true);
				const int idx = ((rel.Y - SB_LIST_Y0) + (int)SB.list_scroll) / SB_ROW_STRIDE;
				const int inRowY = ((rel.Y - SB_LIST_Y0) + (int)SB.list_scroll) % SB_ROW_STRIDE;
				if(idx >= 0 && idx < (int)SB.filtered.size() && inRowY <= SB_ROW_H) {
					const auto* room = SB.filtered[idx].room;
					if(rel.X >= 886 && rel.X <= 988) {
						SB.selected_room_id = room->id;
						IntentarUnirseSala(room);
						return true;
					}
					if(SB.last_click_room_id == room->id && (reloj - SB.last_click_t) < 420.f) {
						SB.last_click_room_id = 0;
						IntentarUnirseSala(room);
						return true;
					}
					SonidoMomento("clic");
					SB.selected_room_id = room->id;
					SB.last_click_room_id = room->id;
					SB.last_click_t = reloj;
					return true;
				}
			}
		}
	}
	return false;
}

} // namespace fino
} // namespace ygo

// ============================================================================
// Etapa 11 — Lobby / Sala de Espera (wHostPrepare) y Modal de Contrasena (wRoomPassword)
// Reemplaza visualmente los paneles grises legacy de Irrlicht manteniendo 100%
// los controles, paquetes CTOS/STOC y callbacks nativos de EDOPro.
// ============================================================================

#include "../fino_internal.h"
#include "duelclient.h"
#include "bufferio.h"
#include "utils.h"

namespace ygo {
namespace fino {
namespace {

struct LobbyHitBtn {
	irr::core::recti rect;
	int id = 0;
	int param = 0;
	bool enabled = true;
};

enum LobbyBtnId {
	LB_NONE = 0,
	LB_LEAVE,
	LB_TO_DUELIST,
	LB_TO_OBSERVER,
	LB_SETTINGS,
	LB_KICK,
	LB_DECK_DROP,
	LB_READY,
	LB_NOT_READY,
	LB_START,
	LB_WINDBOT,
	LB_CHAT_INPUT,
	LB_CHAT_SEND
};

struct LobbyChatItem {
	std::wstring sender;
	std::wstring body;
	int kind = 0; // 0 = system, 1 = self, 2 = team1/other, 3 = team2
};

struct LobbyState {
	bool was_active = false;
	float enter_a = 0.f;
	irr::core::vector2di mouse{ 0, 0 };
	std::vector<LobbyHitBtn> botones;

	// Dropdown de seleccion de mazo (con busqueda y scroll)
	bool deck_open = false;
	irr::core::recti deck_btn_rect;
	irr::core::recti deck_pop_rect;
	irr::core::recti deck_sb_track;
	std::wstring deck_filter;
	std::vector<int> deck_indices;
	float deck_scroll = 0.f;
	float deck_scroll_obj = 0.f;
	float deck_max_scroll = 0.f;
	bool deck_drag_sb = false;

	// Scroll de reglas
	irr::core::recti rules_rect;
	float rules_scroll = 0.f;
	float rules_scroll_obj = 0.f;
	float rules_max_scroll = 0.f;

	// Chat integrado de sala (sincronizado con mainGame->lstChat)
	irr::core::recti chat_list_rect;
	irr::core::recti chat_input_rect;
	irr::core::recti chat_sb_track;
	std::vector<LobbyChatItem> chat_items;
	size_t chat_synced = 0;
	std::wstring chat_last_tail;
	float chat_scroll = 0.f;
	float chat_scroll_obj = 0.f;
	float chat_max_scroll = 0.f;
	bool chat_stick_bottom = true;
	bool chat_drag_sb = false;
	bool chat_focused = false;
	std::wstring chat_input;
	size_t chat_caret = 0;
	bool chat_select_all = false;
	float chat_caret_t = 0.f;

	// Modal de contrasena de sala (wRoomPassword)
	bool pw_was_open = false;
	float pw_anim = 0.f;
	std::wstring pw_text;
	size_t pw_caret = 0;
	bool pw_select_all = false;
	bool pw_reveal = false;
	float pw_caret_t = 0.f;
	irr::core::recti pw_modal_rect;
	irr::core::recti pw_input_rect;
	irr::core::recti pw_eye_rect;
	irr::core::recti pw_ok_rect;
	irr::core::recti pw_cancel_rect;
} LB;

constexpr size_t LOBBY_CHAT_MAX = 220;
constexpr size_t ROOM_PW_MAX = 32;

bool EstaCerrandoVentana(irr::gui::IGUIElement* win) {
	if(!mainGame || !win)
		return false;
	for(const auto& f : mainGame->fadingList) {
		if(f.guiFading == win && !f.isFadein)
			return true;
	}
	return false;
}

void OcultarVentanaConFadeLobby(irr::gui::IGUIElement* win) {
	if(!mainGame || !win)
		return;
	OcultarOriginal(win);
	for(auto& f : mainGame->fadingList) {
		if(f.guiFading == win && f.fadingSize.UpperLeftCorner.X > -5000) {
			const irr::core::vector2di off(-20000, 0);
			f.fadingSize += off;
			f.fadingUL += off;
			f.fadingLR += off;
		}
	}
}

void RestaurarVentanaConFadeLobby(irr::gui::IGUIElement* win) {
	if(!mainGame || !win)
		return;
	RestaurarOriginal(win);
	for(auto& f : mainGame->fadingList) {
		if(f.guiFading == win && f.fadingSize.UpperLeftCorner.X < -5000) {
			const irr::core::vector2di off(20000, 0);
			f.fadingSize += off;
			f.fadingUL += off;
			f.fadingLR += off;
		}
	}
}

std::wstring LeerPortapapelesLobby() {
	if(!mainGame || !mainGame->device || !mainGame->device->getOSOperator())
		return {};
	const wchar_t* clip = mainGame->device->getOSOperator()->getTextFromClipboard();
	if(!clip || !clip[0])
		return {};
	std::wstring out;
	for(const wchar_t* p = clip; *p; ++p) {
		wchar_t ch = *p;
		if(ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
		if(ch >= 0x20 && ch != 0x7F)
			out.push_back(ch);
	}
	return out;
}

bool ManejarTeclaTexto(const irr::SEvent& ev, std::wstring& txt, size_t& caret, bool& selectAll, float& blinkT, size_t maxLen) {
	if(ev.EventType != irr::EET_KEY_INPUT_EVENT || !ev.KeyInput.PressedDown)
		return false;
	const auto k = ev.KeyInput.Key;
	blinkT = 0.f;

	if(ev.KeyInput.Control) {
		if(k == irr::KEY_KEY_A) {
			selectAll = !txt.empty();
			caret = txt.size();
			return true;
		}
		if(k == irr::KEY_KEY_V) {
			const std::wstring pasted = LeerPortapapelesLobby();
			if(!pasted.empty()) {
				if(selectAll) { txt.clear(); caret = 0; selectAll = false; }
				const size_t avail = (txt.size() < maxLen) ? (maxLen - txt.size()) : 0;
				const std::wstring piece = pasted.substr(0, avail);
				txt.insert(caret, piece);
				caret += piece.size();
			}
			return true;
		}
		return false;
	}

	if(k == irr::KEY_LEFT)  { selectAll = false; if(caret > 0) --caret; return true; }
	if(k == irr::KEY_RIGHT) { selectAll = false; if(caret < txt.size()) ++caret; return true; }
	if(k == irr::KEY_HOME)  { selectAll = false; caret = 0; return true; }
	if(k == irr::KEY_END)   { selectAll = false; caret = txt.size(); return true; }
	if(k == irr::KEY_BACK) {
		if(selectAll) { txt.clear(); caret = 0; selectAll = false; }
		else if(caret > 0) { txt.erase(caret - 1, 1); --caret; }
		return true;
	}
	if(k == irr::KEY_DELETE) {
		if(selectAll) { txt.clear(); caret = 0; selectAll = false; }
		else if(caret < txt.size()) { txt.erase(caret, 1); }
		return true;
	}
	const wchar_t ch = ev.KeyInput.Char;
	if(ch >= 0x20 && ch != 0x7F) {
		if(selectAll) { txt.clear(); caret = 0; selectAll = false; }
		if(txt.size() < maxLen) {
			txt.insert(caret, 1, ch);
			++caret;
		}
		return true;
	}
	return false;
}

bool ContieneInsensible(const std::wstring& hay, const std::wstring& needle) {
	if(needle.empty()) return true;
	auto low = [](wchar_t c) -> wchar_t {
		return (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : (wchar_t)towlower(c);
	};
	if(needle.size() > hay.size()) return false;
	for(size_t i = 0; i + needle.size() <= hay.size(); ++i) {
		bool ok = true;
		for(size_t j = 0; j < needle.size(); ++j) {
			if(low(hay[i + j]) != low(needle[j])) { ok = false; break; }
		}
		if(ok) return true;
	}
	return false;
}

SColor MezclarCol(SColor a, SColor b, float t) {
	t = clamp01(t);
	auto lerpU = [t](irr::u32 x, irr::u32 y) -> irr::u32 {
		return (irr::u32)std::lround((float)x + ((float)y - (float)x) * t);
	};
	return SColor(lerpU(a.getAlpha(), b.getAlpha()), lerpU(a.getRed(), b.getRed()),
				  lerpU(a.getGreen(), b.getGreen()), lerpU(a.getBlue(), b.getBlue()));
}

void BotonLobby(const irr::core::recti& r, const std::wstring& label, int id, int param,
				SColor accent, bool primary, bool enabled, float alfa, float s, bool active = false) {
	LB.botones.push_back({ r, id, param, enabled });
	const bool hov = enabled && !LB.deck_open && !IsRoomPasswordOpen() && !IsSettingsOpen() && !IsFileSaveOpen() && r.isPointInside(LB.mouse);
	const float x0 = (float)r.UpperLeftCorner.X, y0 = (float)r.UpperLeftCorner.Y;
	const float x1 = (float)r.LowerRightCorner.X, y1 = (float)r.LowerRightCorner.Y;
	const float rad = std::min(8.f * s, (y1 - y0) * 0.44f);

	SColor top, bot, rim, txt;
	if(!enabled) {
		top = SColor(125, 20, 24, 36);
		bot = SColor(140, 14, 17, 26);
		rim = SColor(65, 86, 98, 130);
		txt = SColor(125, 152, 162, 184);
	} else if(primary) {
		top = hov ? MezclarCol(accent, SColor(255, 255, 248, 224), 0.25f) : accent;
		bot = Oscuro(accent, hov ? 0.78f : 0.68f);
		rim = SColor(245, 255, 244, 206);
		txt = SColor(255, 22, 16, 8);
	} else if(active) {
		top = SColor(220, (irr::u32)(22 + accent.getRed() * 0.34f), (irr::u32)(26 + accent.getGreen() * 0.34f), (irr::u32)(38 + accent.getBlue() * 0.34f));
		bot = SColor(232, (irr::u32)(14 + accent.getRed() * 0.22f), (irr::u32)(16 + accent.getGreen() * 0.22f), (irr::u32)(26 + accent.getBlue() * 0.22f));
		rim = SColor(220, accent.getRed(), accent.getGreen(), accent.getBlue());
		txt = SColor(255, 248, 246, 240);
	} else {
		top = hov ? SColor(214, (irr::u32)(26 + accent.getRed() * 0.22f), (irr::u32)(30 + accent.getGreen() * 0.22f), (irr::u32)(46 + accent.getBlue() * 0.22f))
				  : SColor(186, 22, 27, 42);
		bot = hov ? SColor(226, (irr::u32)(16 + accent.getRed() * 0.14f), (irr::u32)(18 + accent.getGreen() * 0.14f), (irr::u32)(30 + accent.getBlue() * 0.14f))
				  : SColor(206, 14, 18, 29);
		rim = hov ? SColor(215, accent.getRed(), accent.getGreen(), accent.getBlue()) : SColor(102, 112, 130, 170);
		txt = hov ? SColor(255, 252, 250, 246) : SColor(238, 224, 232, 246);
	}

	if(!PillSDF(x0, y0, x1, y1, top, bot, rim, rad, 1.f, (primary || hov) ? 0.55f : 0.28f, alfa)) {
		RectV(x0, y0, x1, y1, escala(top, alfa), escala(bot, alfa));
		Contorno(x0, y0, x1 - 1.f, y1 - 1.f, 1.f, escala(rim, alfa));
	}
	if(fMini && !label.empty()) {
		const irr::core::recti tr(r.UpperLeftCorner.X + (int)(8 * s), r.UpperLeftCorner.Y,
								  r.LowerRightCorner.X - (int)(8 * s), r.LowerRightCorner.Y);
		Texto(fMini, label, tr, escala(txt, alfa), true, &tr);
	}
}

void SincronizarChatSala() {
	auto g = mainGame;
	if(!g || !g->lstChat)
		return;
	const size_t total = (size_t)g->lstChat->getItemCount();
	if(total == 0) {
		if(!LB.chat_items.empty()) {
			LB.chat_items.clear();
			LB.chat_synced = 0;
			LB.chat_last_tail.clear();
			LB.chat_scroll = LB.chat_scroll_obj = LB.chat_max_scroll = 0.f;
			LB.chat_stick_bottom = true;
		}
		return;
	}
	const wchar_t* tailPtr = g->lstChat->getListItem((irr::u32)(total - 1));
	const std::wstring curTail = tailPtr ? std::wstring(tailPtr) : L"";
	const bool resetNeeded = (total < LB.chat_synced) || (total == LB.chat_synced && curTail != LB.chat_last_tail);

	auto parseItem = [&](const std::wstring& line) -> LobbyChatItem {
		LobbyChatItem it;
		const size_t colon = line.find(L": ");
		if(colon != std::wstring::npos && colon > 0 && colon < 40) {
			it.sender = line.substr(0, colon);
			it.body = line.substr(colon + 2);
			if(it.sender == L"System" || it.sender == L"Sistema" || it.sender == L"Debug" ||
			   it.sender == gDataManager->GetSysString(1439) || it.sender == gDataManager->GetSysString(1440)) {
				it.kind = 0;
			} else if(gGameConfig && !gGameConfig->nickname.empty() && it.sender == gGameConfig->nickname) {
				it.kind = 1;
			} else {
				it.kind = 2;
				const int t1 = std::max(0, std::min(6, (int)g->dInfo.team1));
				const int tot = std::max(0, std::min(6, (int)(g->dInfo.team1 + g->dInfo.team2)));
				for(int i = t1; i < tot; ++i) {
					if(g->stHostPrepDuelist[i] && it.sender == g->stHostPrepDuelist[i]->getText()) {
						it.kind = 3;
						break;
					}
				}
			}
		} else {
			it.body = line;
			it.kind = 0;
		}
		return it;
	};

	if(resetNeeded) {
		LB.chat_items.clear();
		LB.chat_items.reserve(total);
		for(size_t i = 0; i < total; ++i) {
			const wchar_t* s = g->lstChat->getListItem((irr::u32)i);
			LB.chat_items.push_back(parseItem(s ? std::wstring(s) : L""));
		}
		LB.chat_synced = total;
		LB.chat_last_tail = curTail;
		LB.chat_stick_bottom = true;
	} else if(total > LB.chat_synced) {
		for(size_t i = LB.chat_synced; i < total; ++i) {
			const wchar_t* s = g->lstChat->getListItem((irr::u32)i);
			LB.chat_items.push_back(parseItem(s ? std::wstring(s) : L""));
		}
		LB.chat_synced = total;
		LB.chat_last_tail = curTail;
		if(LB.chat_stick_bottom)
			LB.chat_scroll_obj = 1e9f;
	}
}

void EnviarChatSala() {
	auto g = mainGame;
	if(!g) return;
	size_t ini = 0, fin = LB.chat_input.size();
	while(ini < fin && (LB.chat_input[ini] == L' ' || LB.chat_input[ini] == L'\t')) ++ini;
	while(fin > ini && (LB.chat_input[fin - 1] == L' ' || LB.chat_input[fin - 1] == L'\t')) --fin;
	if(fin > ini) {
		const std::wstring msg = LB.chat_input.substr(ini, fin - ini);
		uint16_t msgbuf[256];
		const int len = BufferIO::EncodeUTF16(msg, msgbuf, 256);
		if(len > 0)
			DuelClient::SendBufferToServer(CTOS_CHAT, msgbuf, (size_t)len * sizeof(uint16_t));
	}
	LB.chat_input.clear();
	LB.chat_caret = 0;
	LB.chat_select_all = false;
	LB.chat_stick_bottom = true;
}

void ReconstruirIndiceMazos() {
	LB.deck_indices.clear();
	auto g = mainGame;
	if(!g || !g->cbDeckSelect) return;
	const int n = (int)g->cbDeckSelect->getItemCount();
	LB.deck_indices.reserve((size_t)n);
	for(int i = 0; i < n; ++i) {
		const wchar_t* item = g->cbDeckSelect->getItem((irr::u32)i);
		const std::wstring name = item ? std::wstring(item) : L"";
		if(ContieneInsensible(name, LB.deck_filter))
			LB.deck_indices.push_back(i);
	}
}

void SincronizarWidgetsLobby(bool activo) {
	auto g = mainGame;
	if(!g) return;
	if(activo) {
		OcultarVentanaConFadeLobby(g->wHostPrepare);
		OcultarVentanaConFadeLobby(g->wHostPrepareL);
		OcultarVentanaConFadeLobby(g->wHostPrepareR);
		OcultarOriginal(g->wChat);
		if(!LB.was_active) {
			LB.was_active = true;
			LB.enter_a = 0.f;
			LB.deck_open = false;
			LB.deck_filter.clear();
			LB.deck_scroll = LB.deck_scroll_obj = 0.f;
			LB.rules_scroll = LB.rules_scroll_obj = 0.f;
			LB.chat_focused = false;
			LB.chat_input.clear();
			LB.chat_caret = 0;
			LB.chat_select_all = false;
			LB.chat_stick_bottom = true;
		}
	} else if(LB.was_active) {
		LB.was_active = false;
		LB.deck_open = false;
		LB.chat_focused = false;
		RestaurarVentanaConFadeLobby(g->wHostPrepare);
		RestaurarVentanaConFadeLobby(g->wHostPrepareL);
		RestaurarVentanaConFadeLobby(g->wHostPrepareR);
		if(!g->dInfo.isInDuel)
			RestaurarOriginal(g->wChat);
	}
}

// Parsea lineas no vacias de un bloque de texto de reglas de EDOPro
std::vector<std::wstring> DividirLineasReglas(const wchar_t* raw) {
	std::vector<std::wstring> out;
	if(!raw || !raw[0]) return out;
	std::wstring cur;
	for(const wchar_t* p = raw; ; ++p) {
		if(*p == L'\n' || *p == L'\r' || *p == L'\0') {
			size_t a = 0, b = cur.size();
			while(a < b && cur[a] == L' ') ++a;
			while(b > a && cur[b - 1] == L' ') --b;
			if(b > a)
				out.push_back(cur.substr(a, b - a));
			cur.clear();
			if(*p == L'\0') break;
		} else {
			cur.push_back(*p);
		}
	}
	return out;
}

void ConfirmarContrasenaSala() {
	auto g = mainGame;
	if(!g || !g->wRoomPassword || !g->ebRPName || !g->btnRPYes)
		return;
	if(LB.pw_text.empty())
		return;
	g->ebRPName->setText(LB.pw_text.c_str());
	RestaurarOriginal(g->wRoomPassword);
	LB.pw_was_open = false;
	GUIUtils::ClickButton(g->device, g->btnRPYes);
}

void CancelarContrasenaSala() {
	auto g = mainGame;
	if(!g || !g->wRoomPassword || !g->btnRPNo)
		return;
	RestaurarOriginal(g->wRoomPassword);
	LB.pw_was_open = false;
	GUIUtils::ClickButton(g->device, g->btnRPNo);
}

void DibujarModalContrasena(float dt, float s) {
	auto g = mainGame;
	const bool abierta = IsRoomPasswordOpen();
	if(!abierta) {
		if(LB.pw_was_open) {
			LB.pw_was_open = false;
			RestaurarOriginal(g->wRoomPassword);
		}
		LB.pw_anim = 0.f;
		return;
	}

	OcultarOriginal(g->wRoomPassword);
	if(!LB.pw_was_open) {
		LB.pw_was_open = true;
		LB.pw_anim = 0.f;
		LB.pw_text = (g->ebRPName && g->ebRPName->getText()) ? std::wstring(g->ebRPName->getText()) : L"";
		LB.pw_caret = LB.pw_text.size();
		LB.pw_select_all = !LB.pw_text.empty();
		LB.pw_reveal = false;
		LB.pw_caret_t = 0.f;
	}
	LB.pw_anim = std::min(1.f, LB.pw_anim + dt / 150.f);
	LB.pw_caret_t += dt;

	FuentesHUD();
	FuentesPanel();
	auto* fTitle = fNom ? fNom : fPan;
	auto* fBody = fMini ? fMini : fTexto;
	if(!fTitle || !fBody) return;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float a = easeOutCubic(LB.pw_anim);

	// Velo oscuro suave
	RectV(0.f, 0.f, W, H, SColor((irr::u32)(135 * a), 4, 6, 12), SColor((irr::u32)(155 * a), 2, 4, 8));

	const float mw = std::min(W - 32.f * s, 386.f * s);
	const float mh = 186.f * s;
	const float mx0 = (W - mw) * 0.5f;
	const float my0 = (H - mh) * 0.48f + (1.f - a) * 14.f * s;
	const float mx1 = mx0 + mw, my1 = my0 + mh;
	LB.pw_modal_rect = irr::core::recti((int)mx0, (int)my0, (int)mx1, (int)my1);

	const SColor rimCol(210, 236, 194, 86);
	if(!PanelVidrio(mx0, my0, mx1, my1, SColor(226, 15, 19, 32), SColor(242, 9, 12, 22), rimCol, 12.f, a, 0.72f)) {
		RectV(mx0, my0, mx1, my1, escala(SColor(242, 14, 18, 30), a), escala(SColor(248, 8, 11, 20), a));
		Contorno(mx0, my0, mx1 - 1.f, my1 - 1.f, 1.f, escala(rimCol, a));
	}

	const float padX = 20.f * s;
	// Titulo y subtitulo
	Texto(fTitle, Tr(L"Room Password", L"Contraseña de sala"),
		  irr::core::recti((int)(mx0 + padX), (int)(my0 + 16.f * s), (int)(mx1 - padX), (int)(my0 + 42.f * s)),
		  escala(SColor(255, 250, 236, 192), a));
	Texto(fBody, Tr(L"Enter the password to join this private room", L"Ingresa la contraseña para entrar a esta sala privada"),
		  irr::core::recti((int)(mx0 + padX), (int)(my0 + 44.f * s), (int)(mx1 - padX), (int)(my0 + 64.f * s)),
		  escala(SColor(215, 184, 196, 220), a));

	// Campo de entrada + boton mostrar/ocultar
	const float inY0 = my0 + 74.f * s, inH = 34.f * s, inY1 = inY0 + inH;
	const float eyeW = 54.f * s;
	const float inX0 = mx0 + padX, inX1 = mx1 - padX - eyeW - 6.f * s;
	LB.pw_input_rect = irr::core::recti((int)inX0, (int)inY0, (int)inX1, (int)inY1);
	LB.pw_eye_rect = irr::core::recti((int)(inX1 + 6.f * s), (int)inY0, (int)(mx1 - padX), (int)inY1);

	if(!PillSDF(inX0, inY0, inX1, inY1, SColor(235, 9, 12, 22), SColor(242, 13, 17, 30),
				SColor(200, 236, 194, 86), 8.f * s, 1.15f, 0.25f, a)) {
		RectV(inX0, inY0, inX1, inY1, escala(SColor(235, 10, 12, 22), a), escala(SColor(242, 14, 18, 30), a));
		Contorno(inX0, inY0, inX1 - 1.f, inY1 - 1.f, 1.f, escala(SColor(200, 236, 194, 86), a));
	}

	const std::wstring shown = LB.pw_reveal ? LB.pw_text : std::wstring(LB.pw_text.size(), L'•');
	const irr::core::recti rInTxt((int)(inX0 + 10.f * s), (int)inY0, (int)(inX1 - 10.f * s), (int)inY1);
	if(shown.empty()) {
		Texto(fBody, Tr(L"Password...", L"Contraseña..."), rInTxt, escala(SColor(135, 154, 168, 196), a), false, &rInTxt);
	} else {
		if(LB.pw_select_all) {
			const float selW = std::min((float)(rInTxt.getWidth()), (float)AnchoTexto(fBody, shown));
			RectV((float)rInTxt.UpperLeftCorner.X, inY0 + 6.f * s, (float)rInTxt.UpperLeftCorner.X + selW, inY1 - 6.f * s,
				  escala(SColor(90, 240, 196, 76), a), escala(SColor(90, 240, 196, 76), a));
		}
		Texto(fBody, shown, rInTxt, escala(SColor(255, 244, 246, 252), a), false, &rInTxt);
	}
	// Caret parpadeante
	if(std::fmod(LB.pw_caret_t, 1000.f) < 550.f) {
		const size_t cpos = std::min(LB.pw_caret, shown.size());
		const float cx = (float)rInTxt.UpperLeftCorner.X + (float)AnchoTexto(fBody, shown.substr(0, cpos));
		if(cx <= (float)rInTxt.LowerRightCorner.X + 2.f)
			Linea(cx, inY0 + 7.f * s, cx, inY1 - 7.f * s, std::max(1.5f, 1.6f * s), escala(SColor(255, 248, 212, 104), a));
	}

	// Boton Ver / Ocultar
	const bool hovEye = LB.pw_eye_rect.isPointInside(LB.mouse);
	const SColor eyeTop = hovEye ? SColor(220, 42, 50, 74) : SColor(186, 22, 27, 42);
	const SColor eyeBot = hovEye ? SColor(232, 26, 32, 50) : SColor(206, 14, 18, 29);
	const SColor eyeRim = hovEye ? SColor(200, 236, 194, 86) : SColor(96, 112, 132, 172);
	if(!PillSDF((float)LB.pw_eye_rect.UpperLeftCorner.X, inY0, (float)LB.pw_eye_rect.LowerRightCorner.X, inY1,
				eyeTop, eyeBot, eyeRim, 8.f * s, 1.f, 0.25f, a))
		RectV((float)LB.pw_eye_rect.UpperLeftCorner.X, inY0, (float)LB.pw_eye_rect.LowerRightCorner.X, inY1, escala(eyeTop, a), escala(eyeBot, a));
	Texto(fBody, LB.pw_reveal ? Tr(L"Hide", L"Ocultar") : Tr(L"Show", L"Ver"),
		  LB.pw_eye_rect, escala(SColor(235, 214, 224, 244), a), true);

	// Botones Cancelar y Entrar
	const float btnY0 = my1 - 52.f * s, btnY1 = my1 - 18.f * s;
	const float btnW = 124.f * s;
	LB.pw_ok_rect = irr::core::recti((int)(mx1 - padX - btnW), (int)btnY0, (int)(mx1 - padX), (int)btnY1);
	LB.pw_cancel_rect = irr::core::recti((int)(mx1 - padX - btnW * 2.f - 10.f * s), (int)btnY0, (int)(mx1 - padX - btnW - 10.f * s), (int)btnY1);

	const bool hovCancel = LB.pw_cancel_rect.isPointInside(LB.mouse);
	const bool canOk = !LB.pw_text.empty();
	const bool hovOk = canOk && LB.pw_ok_rect.isPointInside(LB.mouse);

	if(!PillSDF((float)LB.pw_cancel_rect.UpperLeftCorner.X, btnY0, (float)LB.pw_cancel_rect.LowerRightCorner.X, btnY1,
				hovCancel ? SColor(218, 46, 52, 72) : SColor(186, 22, 27, 42),
				hovCancel ? SColor(230, 28, 32, 48) : SColor(206, 14, 18, 29),
				hovCancel ? SColor(200, 178, 192, 222) : SColor(96, 112, 132, 172), 8.f * s, 1.f, 0.28f, a))
		RectV((float)LB.pw_cancel_rect.UpperLeftCorner.X, btnY0, (float)LB.pw_cancel_rect.LowerRightCorner.X, btnY1, SColor(200, 22, 27, 42), SColor(210, 14, 18, 29));
	Texto(fBody, Tr(L"Cancel", L"Cancelar"), LB.pw_cancel_rect, escala(SColor(238, 224, 232, 246), a), true);

	const SColor okTop = canOk ? (hovOk ? SColor(255, 255, 226, 128) : SColor(255, 244, 198, 72)) : SColor(125, 24, 28, 40);
	const SColor okBot = canOk ? (hovOk ? SColor(255, 218, 162, 46) : SColor(255, 194, 136, 30)) : SColor(140, 16, 19, 28);
	const SColor okRim = canOk ? SColor(245, 255, 244, 206) : SColor(65, 86, 98, 130);
	if(!PillSDF((float)LB.pw_ok_rect.UpperLeftCorner.X, btnY0, (float)LB.pw_ok_rect.LowerRightCorner.X, btnY1,
				okTop, okBot, okRim, 8.f * s, 1.f, canOk ? 0.55f : 0.15f, a))
		RectV((float)LB.pw_ok_rect.UpperLeftCorner.X, btnY0, (float)LB.pw_ok_rect.LowerRightCorner.X, btnY1, escala(okTop, a), escala(okBot, a));
	Texto(fBody, Tr(L"Join Room", L"Entrar"), LB.pw_ok_rect,
		  escala(canOk ? SColor(255, 22, 16, 8) : SColor(125, 152, 162, 184), a), true);
}

void DibujarDropdownMazos(float dt, float s) {
	if(!LB.deck_open) return;
	auto g = mainGame;
	if(!g || !g->cbDeckSelect || !fMini) return;

	ReconstruirIndiceMazos();
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;

	const float rowH = 27.f * s;
	const float searchH = 30.f * s;
	const float pad = 8.f * s;
	const float popW = std::max(250.f * s, (float)LB.deck_btn_rect.getWidth());
	const int nShown = (int)LB.deck_indices.size();
	const float listH = std::min(220.f * s, std::max(rowH * 1.4f, (float)std::max(1, nShown) * rowH));
	const float popH = pad * 2.f + searchH + 6.f * s + listH;

	float x0 = (float)LB.deck_btn_rect.UpperLeftCorner.X;
	if(x0 + popW > W - 12.f * s) x0 = W - popW - 12.f * s;
	x0 = std::max(12.f * s, x0);

	// Abrir hacia arriba del boton si abajo no cabe (tipico porque el selector esta en la parte inferior)
	float y0 = (float)LB.deck_btn_rect.UpperLeftCorner.Y - popH - 6.f * s;
	if(y0 < 12.f * s)
		y0 = std::min(H - popH - 12.f * s, (float)LB.deck_btn_rect.LowerRightCorner.Y + 6.f * s);
	const float x1 = x0 + popW, y1 = y0 + popH;
	LB.deck_pop_rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);

	if(!PanelVidrio(x0, y0, x1, y1, SColor(236, 14, 18, 30), SColor(246, 8, 11, 20), SColor(195, 236, 194, 86), 10.f, 1.f, 0.72f)) {
		RectV(x0, y0, x1, y1, SColor(246, 14, 18, 30), SColor(250, 8, 11, 20));
		Contorno(x0, y0, x1 - 1.f, y1 - 1.f, 1.f, SColor(195, 236, 194, 86));
	}

	// Barra de filtro rapido (escribe para filtrar mazos)
	const float sx0 = x0 + pad, sy0 = y0 + pad, sx1 = x1 - pad, sy1 = sy0 + searchH;
	if(!PillSDF(sx0, sy0, sx1, sy1, SColor(232, 9, 12, 22), SColor(238, 13, 17, 29),
				SColor(130, 126, 146, 190), 7.f * s, 1.f, 0.2f, 1.f))
		RectV(sx0, sy0, sx1, sy1, SColor(232, 9, 12, 22), SColor(238, 13, 17, 29));
	const irr::core::recti rSearch((int)(sx0 + 10.f * s), (int)sy0, (int)(sx1 - 10.f * s), (int)sy1);
	if(LB.deck_filter.empty()) {
		Texto(fMini, Tr(L"Type to filter decks...", L"Escribe para filtrar mazos..."),
			  rSearch, SColor(130, 160, 172, 198), false, &rSearch);
	} else {
		Texto(fMini, LB.deck_filter, rSearch, SColor(255, 246, 248, 255), false, &rSearch);
	}

	const float ly0 = sy1 + 6.f * s, ly1 = y1 - pad;
	const float viewH = std::max(1.f, ly1 - ly0);
	const float totalH = (float)nShown * rowH;
	LB.deck_max_scroll = std::max(0.f, totalH - viewH);
	LB.deck_scroll_obj = std::clamp(LB.deck_scroll_obj, 0.f, LB.deck_max_scroll);
	if(LB.deck_drag_sb)
		LB.deck_scroll = LB.deck_scroll_obj;
	else
		LB.deck_scroll += (LB.deck_scroll_obj - LB.deck_scroll) * std::min(1.f, dt / 70.f);

	const bool hasSB = LB.deck_max_scroll > 1.f;
	const float sbW = hasSB ? 10.f * s : 0.f;
	const irr::core::recti clip((int)(x0 + pad), (int)ly0, (int)(x1 - pad - sbW), (int)ly1);
	const int curSel = g->cbDeckSelect->getSelected();

	if(nShown == 0) {
		Texto(fMini, Tr(L"No matching decks", L"Sin mazos coincidentes"), clip, SColor(160, 164, 176, 200), true, &clip);
	} else {
		for(int i = 0; i < nShown; ++i) {
			const float ry0 = ly0 + i * rowH - LB.deck_scroll;
			const float ry1 = ry0 + rowH;
			if(ry1 < ly0 || ry0 > ly1) continue;
			const int realIdx = LB.deck_indices[(size_t)i];
			const bool isSel = (realIdx == curSel);
			const irr::core::recti rr(clip.UpperLeftCorner.X, (int)std::max(ly0, ry0), clip.LowerRightCorner.X, (int)std::min(ly1, ry1));
			const bool hov = !LB.deck_drag_sb && rr.isPointInside(LB.mouse);
			if(isSel || hov) {
				const SColor bg = isSel ? SColor(160, 134, 98, 28) : SColor(135, 34, 42, 66);
				const SColor brd = isSel ? SColor(190, 240, 198, 82) : SColor(75, 118, 138, 184);
				if(!PillSDF((float)rr.UpperLeftCorner.X, (float)rr.UpperLeftCorner.Y + 1.f, (float)rr.LowerRightCorner.X, (float)rr.LowerRightCorner.Y - 1.f,
							bg, Oscuro(bg, 0.78f), brd, 6.f * s, 1.f, 0.25f, 1.f))
					RectV((float)rr.UpperLeftCorner.X, (float)rr.UpperLeftCorner.Y + 1.f, (float)rr.LowerRightCorner.X, (float)rr.LowerRightCorner.Y - 1.f, bg, bg);
			}
			const wchar_t* nm = g->cbDeckSelect->getItem((irr::u32)realIdx);
			const irr::core::recti rTxt(clip.UpperLeftCorner.X + (int)(10 * s), (int)ry0, clip.LowerRightCorner.X - (int)(10 * s), (int)ry1);
			Texto(fMini, nm ? std::wstring(nm) : L"", rTxt,
				  isSel ? SColor(255, 255, 232, 152) : SColor(240, 228, 234, 246), false, &clip);
		}
	}

	if(hasSB) {
		const float sbx = x1 - pad - 4.f * s;
		LB.deck_sb_track = irr::core::recti((int)(sbx - 7.f * s), (int)ly0, (int)(sbx + 7.f * s), (int)ly1);
		const float th = std::max(1.f, ly1 - ly0);
		const float thumbH = std::max(22.f * s, th * viewH / std::max(1.f, totalH));
		const float thumbY = ly0 + (th - thumbH) * (LB.deck_scroll / LB.deck_max_scroll);
		RectV(sbx - 2.f, ly0, sbx + 2.f, ly1, SColor(70, 150, 165, 195), SColor(70, 150, 165, 195));
		PillSDF(sbx - 2.5f, thumbY, sbx + 2.5f, thumbY + thumbH,
				SColor(235, 245, 206, 98), SColor(235, 198, 144, 38), SColor(200, 255, 240, 190), 2.5f, 0.8f, 0.35f, 1.f);
	} else {
		LB.deck_sb_track = irr::core::recti();
		LB.deck_drag_sb = false;
	}
}

} // namespace

bool IsLobbyActive() {
	auto g = mainGame;
	if(!g || g->dInfo.isInDuel || g->is_building)
		return false;
	return g->wHostPrepare && g->wHostPrepare->isVisible() && !EstaCerrandoVentana(g->wHostPrepare);
}

bool IsRoomPasswordOpen() {
	auto g = mainGame;
	return g && g->wRoomPassword && g->wRoomPassword->isVisible() && !EstaCerrandoVentana(g->wRoomPassword);
}

void DrawLobby() {
	auto g = mainGame;
	if(!g) return;
	const bool activo = IsLobbyActive();
	SincronizarWidgetsLobby(activo);
	if(!activo)
		return;

	FuentesHUD();
	FuentesPanel();
	TexturasHUD();
	auto* fTitle = fNom ? fNom : fPan;
	auto* fBody = fMini ? fMini : fTexto;
	if(!fTitle || !fBody) return;

	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	LB.enter_a = std::min(1.f, LB.enter_a + dt / 180.f);
	LB.chat_caret_t += dt;
	LB.mouse = g->device->getCursorControl()->getPosition();
	LB.botones.clear();

	SincronizarChatSala();

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float s = std::max(0.75f, H / 640.f);
	const float a = easeOutCubic(LB.enter_a);

	const float margin = 20.f * s;
	const float maxW = std::min(W - margin * 2.f, 1080.f * s);
	const float leftX = (W - maxW) * 0.5f;
	const float rightX = leftX + maxW;

	// =========================================================================
	// 1) Barra superior limpia (Salir, Titulo + Formato, Espectadores, Rol, Ajustes)
	// =========================================================================
	const float topY0 = 16.f * s;
	const float topH = 50.f * s;
	const float topY1 = topY0 + topH;
	if(!PanelVidrio(leftX, topY0, rightX, topY1, SColor(214, 14, 18, 30), SColor(234, 9, 12, 22), SColor(145, 134, 152, 198), 11.f, a, 0.65f)) {
		RectV(leftX, topY0, rightX, topY1, escala(SColor(235, 14, 18, 30), a), escala(SColor(242, 9, 12, 22), a));
		Contorno(leftX, topY0, rightX - 1.f, topY1 - 1.f, 1.f, escala(SColor(145, 134, 152, 198), a));
	}

	const float padBar = 10.f * s;
	const float btnBarH = 30.f * s;
	const float btnBarY0 = topY0 + (topH - btnBarH) * 0.5f;
	const float btnBarY1 = btnBarY0 + btnBarH;

	// Boton Salir de sala
	const std::wstring leaveTxt = Tr(L"← Leave", L"← Salir");
	const float leaveW = std::max(84.f * s, (float)AnchoTexto(fBody, leaveTxt) + 24.f * s);
	BotonLobby(irr::core::recti((int)(leftX + padBar), (int)btnBarY0, (int)(leftX + padBar + leaveW), (int)btnBarY1),
			   leaveTxt, LB_LEAVE, 0, SColor(255, 232, 92, 96), false, true, a, s);

	// Titulo y formato de sala
	float curX = leftX + padBar + leaveW + 14.f * s;
	const std::wstring roomTitle = Tr(L"Duel Room", L"Sala de Duelo");
	const float titleW = (float)AnchoTexto(fTitle, roomTitle);
	Texto(fTitle, roomTitle, irr::core::recti((int)curX, (int)topY0, (int)(curX + titleW + 6.f), (int)topY1),
		  escala(SColor(255, 248, 244, 234), a));
	curX += titleW + 12.f * s;

	const int t1 = std::max(1, std::min(3, (int)g->dInfo.team1));
	const int t2 = std::max(1, std::min(3, (int)g->dInfo.team2));
	std::wstring modeTag = std::to_wstring(t1) + L"v" + std::to_wstring(t2);
	if(g->dInfo.isRelay)
		modeTag += L" Relay";
	else if(t1 + t2 > 2)
		modeTag += L" Tag";
	if(g->dInfo.best_of > 1)
		modeTag += L" · Bo" + std::to_wstring(g->dInfo.best_of);
	const float tagW = (float)AnchoTexto(fBody, modeTag) + 18.f * s;
	const float tagH = 22.f * s;
	const float tagY0 = topY0 + (topH - tagH) * 0.5f;
	if(!PillSDF(curX, tagY0, curX + tagW, tagY0 + tagH, SColor(190, 96, 74, 24), SColor(210, 62, 46, 14),
				SColor(210, 242, 198, 78), tagH * 0.48f, 1.f, 0.35f, a))
		RectV(curX, tagY0, curX + tagW, tagY0 + tagH, SColor(190, 96, 74, 24), SColor(210, 62, 46, 14));
	Texto(fBody, modeTag, irr::core::recti((int)curX, (int)tagY0, (int)(curX + tagW), (int)(tagY0 + tagH)),
		  escala(SColor(255, 255, 238, 178), a), true);

	// Lado derecho de barra superior: Ajustes + Cambiar Rol + Espectadores
	float rX = rightX - padBar;
	// Boton Ajustes (icono HD 59)
	const float setW = btnBarH;
	const irr::core::recti rSet((int)(rX - setW), (int)btnBarY0, (int)rX, (int)btnBarY1);
	BotonLobby(rSet, L"", LB_SETTINGS, 0, SColor(255, 238, 198, 86), false, true, a, s);
	IconoAtlas(59, (rSet.UpperLeftCorner.X + rSet.LowerRightCorner.X) * 0.5f,
			   (rSet.UpperLeftCorner.Y + rSet.LowerRightCorner.Y) * 0.5f, 16.f * s,
			   escala(SColor(245, 232, 236, 248), a));
	rX -= setW + 8.f * s;

	const bool isSpectator = (g->dInfo.player_type >= (uint8_t)(t1 + t2));
	if(isSpectator) {
		const std::wstring joinD = Tr(L"Join as Duelist", L"Entrar como Duelista");
		const float wD = std::max(122.f * s, (float)AnchoTexto(fBody, joinD) + 24.f * s);
		const bool enD = g->btnHostPrepDuelist && g->btnHostPrepDuelist->isEnabled();
		BotonLobby(irr::core::recti((int)(rX - wD), (int)btnBarY0, (int)rX, (int)btnBarY1),
				   joinD, LB_TO_DUELIST, 0, SColor(255, 92, 202, 255), false, enD, a, s, true);
		rX -= wD + 8.f * s;
	} else {
		const std::wstring toOb = Tr(L"Spectate", L"Espectar");
		const float wO = std::max(88.f * s, (float)AnchoTexto(fBody, toOb) + 22.f * s);
		const bool enO = g->btnHostPrepOB && g->btnHostPrepOB->isEnabled();
		BotonLobby(irr::core::recti((int)(rX - wO), (int)btnBarY0, (int)rX, (int)btnBarY1),
				   toOb, LB_TO_OBSERVER, 0, SColor(255, 138, 162, 238), false, enO, a, s);
		rX -= wO + 8.f * s;
	}

	// Contador de espectadores (texto limpio, sin tarjeta sobrante)
	const std::wstring obRaw = (g->stHostPrepOB && g->stHostPrepOB->getText()) ? std::wstring(g->stHostPrepOB->getText()) : L"";
	if(!obRaw.empty()) {
		const float obW = (float)AnchoTexto(fBody, obRaw) + 8.f * s;
		Texto(fBody, obRaw, irr::core::recti((int)(rX - obW), (int)topY0, (int)rX, (int)topY1),
			  escala(SColor(200, 178, 192, 218), a), true);
	}

	// =========================================================================
	// 2) Cuerpo principal en 2 columnas limpias
	// =========================================================================
	const float bodyY0 = topY1 + 14.f * s;
	const float bodyY1 = H - 18.f * s;
	const float gapCol = 14.f * s;
	const float leftW = std::floor((maxW - gapCol) * 0.56f);
	const float colLX0 = leftX, colLX1 = leftX + leftW;
	const float colRX0 = colLX1 + gapCol, colRX1 = rightX;

	// ---- Columna Izquierda: Equipos + Selector de Mazo + Acciones ----
	if(!PanelVidrio(colLX0, bodyY0, colLX1, bodyY1, SColor(208, 14, 18, 30), SColor(232, 8, 11, 20), SColor(135, 128, 146, 190), 12.f, a, 0.60f)) {
		RectV(colLX0, bodyY0, colLX1, bodyY1, escala(SColor(232, 14, 18, 30), a), escala(SColor(240, 8, 11, 20), a));
		Contorno(colLX0, bodyY0, colLX1 - 1.f, bodyY1 - 1.f, 1.f, escala(SColor(135, 128, 146, 190), a));
	}

	const float padL = 18.f * s;
	const float footerH = 114.f * s;
	const float slotsBottom = bodyY1 - footerH;
	float cy = bodyY0 + 16.f * s;

	// Dibujo de un equipo (Team 1 oro, Team 2 carmesi) con filas planas limpias (sin tarjetas anidadas)
	auto DibujarEquipo = [&](int teamIdx, int startSlot, int count, SColor accent) {
		const std::wstring hdr = (teamIdx == 0) ? Tr(L"TEAM 1", L"EQUIPO 1") : Tr(L"TEAM 2", L"EQUIPO 2");
		Texto(fBody, hdr, irr::core::recti((int)(colLX0 + padL), (int)cy, (int)(colLX1 - padL), (int)(cy + 18.f * s)),
			  escala(accent, a));
		// Si Tag/Relay y jugador puede cambiar puesto, mostrar boton discreto en cabecera de Team 1
		if(teamIdx == 0 && (t1 + t2 > 2) && !isSpectator && g->btnHostPrepDuelist && g->btnHostPrepDuelist->isEnabled()) {
			const std::wstring swTxt = Tr(L"Switch Slot", L"Cambiar puesto");
			const float swW = std::max(96.f * s, (float)AnchoTexto(fBody, swTxt) + 18.f * s);
			BotonLobby(irr::core::recti((int)(colLX1 - padL - swW), (int)(cy - 4.f * s), (int)(colLX1 - padL), (int)(cy + 20.f * s)),
					   swTxt, LB_TO_DUELIST, 0, SColor(255, 112, 198, 255), false, true, a, s);
		}
		cy += 22.f * s;

		const float rowH = std::min(46.f * s, std::max(34.f * s, (slotsBottom - bodyY0 - 80.f * s) / (float)std::max(2, t1 + t2)));
		for(int k = 0; k < count; ++k) {
			const int slot = startSlot + k;
			const wchar_t* rawNm = (slot < 6 && g->stHostPrepDuelist[slot]) ? g->stHostPrepDuelist[slot]->getText() : L"";
			const std::wstring nm = rawNm ? std::wstring(rawNm) : L"";
			const bool occupied = !nm.empty();
			const bool ready = (slot < 6 && g->chkHostPrepReady[slot] && g->chkHostPrepReady[slot]->isChecked());
			const bool isMe = (slot == (int)g->dInfo.player_type);
			const bool canKick = occupied && !isMe && (slot < 6 && g->btnHostPrepKick[slot] && g->btnHostPrepKick[slot]->isVisible());

			const float rx0 = colLX0 + padL, rx1 = colLX1 - padL;
			const float ry0 = cy, ry1 = cy + rowH;

			// Sutil barra de fila (sin marco pesado; acento sutil si eres tu o si esta Ready)
			const SColor rowBg = isMe ? SColor(92, (irr::u32)(24 + accent.getRed() * 0.16f), (irr::u32)(28 + accent.getGreen() * 0.16f), (irr::u32)(40 + accent.getBlue() * 0.16f))
									  : (occupied ? SColor(65, 22, 27, 42) : SColor(35, 16, 20, 32));
			const SColor rowRim = isMe ? SColor(145, accent.getRed(), accent.getGreen(), accent.getBlue())
									   : (ready ? SColor(125, 76, 214, 152) : SColor(48, 108, 122, 160));
			if(!PillSDF(rx0, ry0, rx1, ry1, rowBg, Oscuro(rowBg, 0.85f), rowRim, 8.f * s, 1.f, isMe ? 0.25f : 0.08f, a))
				RectV(rx0, ry0, rx1, ry1, escala(rowBg, a), escala(rowBg, a));

			// Avatar circular inicial
			const float avD = rowH * 0.64f;
			const float avX = rx0 + 12.f * s + avD * 0.5f;
			const float avY = (ry0 + ry1) * 0.5f;
			Icono(tDisco, avX, avY, avD, escala(occupied ? Oscuro(accent, 0.45f) : SColor(140, 32, 38, 56), a));
			Icono(tAro, avX, avY, avD, escala(occupied ? accent : SColor(90, 98, 112, 146), a));
			const std::wstring ini = occupied ? std::wstring(1, (wchar_t)towupper(nm[0])) : L"·";
			Texto(fBody, ini, irr::core::recti((int)(avX - avD * 0.5f), (int)(avY - avD * 0.5f), (int)(avX + avD * 0.5f), (int)(avY + avD * 0.5f)),
				  escala(occupied ? SColor(255, 252, 250, 246) : SColor(120, 140, 152, 178), a), true);

			// Lado derecho de la fila: Kick (si host) + estado Ready/Pendiente
			float rightLim = rx1 - 10.f * s;
			if(canKick) {
				const float kw = 24.f * s;
				const float ky0 = (ry0 + ry1 - kw) * 0.5f;
				BotonLobby(irr::core::recti((int)(rightLim - kw), (int)ky0, (int)rightLim, (int)(ky0 + kw)),
						   L"×", LB_KICK, slot, SColor(255, 240, 82, 86), false, true, a, s);
				rightLim -= kw + 8.f * s;
			}
			if(occupied) {
				const std::wstring stTxt = ready ? Tr(L"Ready", L"Listo") : Tr(L"Not Ready", L"Pendiente");
				const float stW = (float)AnchoTexto(fBody, stTxt) + 16.f * s;
				const float stH = 21.f * s;
				const float stY0 = (ry0 + ry1 - stH) * 0.5f;
				if(ready) {
					PillSDF(rightLim - stW, stY0, rightLim, stY0 + stH,
							SColor(185, 24, 108, 72), SColor(205, 16, 76, 50), SColor(220, 82, 224, 158), stH * 0.48f, 1.f, 0.35f, a);
					Texto(fBody, stTxt, irr::core::recti((int)(rightLim - stW), (int)stY0, (int)rightLim, (int)(stY0 + stH)),
						  escala(SColor(255, 198, 255, 224), a), true);
				} else {
					Texto(fBody, stTxt, irr::core::recti((int)(rightLim - stW), (int)stY0, (int)rightLim, (int)(stY0 + stH)),
						  escala(SColor(155, 164, 176, 200), a), true);
				}
				rightLim -= stW + 8.f * s;
			}

			// Nombre del jugador + badge "Tu" si corresponde
			const float nameX0 = avX + avD * 0.5f + 12.f * s;
			const std::wstring dispName = occupied ? nm : Tr(L"Waiting for player…", L"Esperando jugador…");
			const irr::core::recti rName((int)nameX0, (int)ry0, (int)std::max(nameX0 + 10.f, rightLim), (int)ry1);
			Texto(occupied ? fTitle : fBody, dispName, rName,
				  escala(occupied ? SColor(255, 246, 248, 254) : SColor(125, 146, 158, 186), a), false, &rName);

			if(isMe && occupied) {
				const float nw = (float)AnchoTexto(fTitle, dispName);
				const std::wstring meTag = Tr(L"You", L"Tú");
				const float mw = (float)AnchoTexto(fBody, meTag) + 12.f * s;
				const float mh = 18.f * s;
				const float mx = nameX0 + nw + 8.f * s;
				if(mx + mw <= rightLim) {
					const float my = (ry0 + ry1 - mh) * 0.5f;
					PillSDF(mx, my, mx + mw, my + mh, SColor(165, 118, 88, 26), SColor(185, 78, 56, 16),
							SColor(195, 242, 198, 78), mh * 0.48f, 1.f, 0.28f, a);
					Texto(fBody, meTag, irr::core::recti((int)mx, (int)my, (int)(mx + mw), (int)(my + mh)),
						  escala(SColor(255, 255, 236, 174), a), true);
				}
			}

			cy += rowH + 6.f * s;
		}
	};

	DibujarEquipo(0, 0, t1, SColor(255, 246, 200, 74));

	// Divisoria limpia "VS" entre ambos equipos
	{
		cy += 4.f * s;
		const float midX = (colLX0 + colLX1) * 0.5f;
		const float vsW = 36.f * s;
		Linea(colLX0 + padL, cy + 8.f * s, midX - vsW * 0.5f, cy + 8.f * s, 1.f, escala(SColor(65, 128, 144, 184), a));
		Linea(midX + vsW * 0.5f, cy + 8.f * s, colLX1 - padL, cy + 8.f * s, 1.f, escala(SColor(65, 128, 144, 184), a));
		Texto(fBody, L"VS", irr::core::recti((int)(midX - vsW * 0.5f), (int)cy, (int)(midX + vsW * 0.5f), (int)(cy + 16.f * s)),
			  escala(SColor(185, 214, 198, 148), a), true);
		cy += 22.f * s;
	}

	DibujarEquipo(1, t1, t2, SColor(255, 238, 86, 82));

	// ---- Pie de Columna Izquierda: Mazo activo + Ready / Start Duel ----
	const float divY = slotsBottom + 2.f * s;
	Linea(colLX0 + padL, divY, colLX1 - padL, divY, 1.f, escala(SColor(70, 124, 142, 184), a));

	// Selector de Mazo
	const float deckY0 = divY + 12.f * s;
	const float deckH = 34.f * s;
	const bool deckEnabled = !isSpectator && g->cbDeckSelect && g->cbDeckSelect->isEnabled();
	const std::wstring deckLbl = Tr(L"Deck", L"Mazo");
	const float deckLblW = std::max(54.f * s, (float)AnchoTexto(fBody, deckLbl) + 12.f * s);
	Texto(fBody, deckLbl, irr::core::recti((int)(colLX0 + padL), (int)deckY0, (int)(colLX0 + padL + deckLblW), (int)(deckY0 + deckH)),
		  escala(SColor(200, 188, 198, 222), a));

	const float dropX0 = colLX0 + padL + deckLblW;
	const float dropX1 = colLX1 - padL;
	LB.deck_btn_rect = irr::core::recti((int)dropX0, (int)deckY0, (int)dropX1, (int)(deckY0 + deckH));
	std::wstring curDeck = Tr(L"Select a deck…", L"Selecciona un mazo…");
	if(g->cbDeckSelect && g->cbDeckSelect->getSelected() >= 0) {
		const wchar_t* sDeck = g->cbDeckSelect->getItem((irr::u32)g->cbDeckSelect->getSelected());
		if(sDeck && sDeck[0]) curDeck = sDeck;
	}
	const std::wstring dropLabel = curDeck + (LB.deck_open ? L"   ▲" : L"   ▼");
	BotonLobby(LB.deck_btn_rect, isSpectator ? Tr(L"Spectating (no deck needed)", L"Espectando (no requiere mazo)") : dropLabel,
			   LB_DECK_DROP, 0, SColor(255, 240, 198, 78), false, deckEnabled, a, s, LB.deck_open);

	// Botones principales de accion: Ready/NotReady + Start Duel (+ WindBot opcional en LAN)
	const float actY0 = deckY0 + deckH + 12.f * s;
	const float actH = 38.f * s;
	const float actY1 = actY0 + actH;
	const bool showReady = g->btnHostPrepReady && g->btnHostPrepReady->isVisible();
	const bool showNotReady = g->btnHostPrepNotReady && g->btnHostPrepNotReady->isVisible();
	const bool showStart = g->btnHostPrepStart && g->btnHostPrepStart->isVisible();
	const bool startEnabled = showStart && g->btnHostPrepStart->isEnabled();
	const bool showBot = g->btnHostPrepWindBot && g->btnHostPrepWindBot->isVisible();

	float actL = colLX0 + padL;
	float actR = colLX1 - padL;
	if(showBot) {
		const float botW = 86.f * s;
		BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)(actL + botW), (int)actY1),
				   Tr(L"AI Bot", L"Bot IA"), LB_WINDBOT, 0, SColor(255, 148, 168, 248), false, true, a, s);
		actL += botW + 10.f * s;
	}

	if((showReady || showNotReady) && showStart) {
		const float avail = actR - actL - 10.f * s;
		const float wReady = avail * 0.46f;
		if(showReady) {
			BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)(actL + wReady), (int)actY1),
					   Tr(L"Ready", L"¡Listo!"), LB_READY, 0, SColor(255, 76, 214, 152), true, true, a, s);
		} else {
			BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)(actL + wReady), (int)actY1),
					   Tr(L"Cancel Ready", L"Quitar Listo"), LB_NOT_READY, 0, SColor(255, 242, 168, 64), false, true, a, s, true);
		}
		BotonLobby(irr::core::recti((int)(actL + wReady + 10.f * s), (int)actY0, (int)actR, (int)actY1),
				   startEnabled ? Tr(L"Start Duel", L"Iniciar Duelo") : Tr(L"Waiting for Ready…", L"Esperando Listo…"),
				   LB_START, 0, SColor(255, 246, 200, 74), startEnabled, startEnabled, a, s);
	} else if(showReady) {
		BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)actR, (int)actY1),
				   Tr(L"Ready", L"¡Listo!"), LB_READY, 0, SColor(255, 76, 214, 152), true, true, a, s);
	} else if(showNotReady) {
		BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)actR, (int)actY1),
				   Tr(L"Cancel Ready", L"Quitar Listo"), LB_NOT_READY, 0, SColor(255, 242, 168, 64), false, true, a, s, true);
	} else if(showStart) {
		BotonLobby(irr::core::recti((int)actL, (int)actY0, (int)actR, (int)actY1),
				   startEnabled ? Tr(L"Start Duel", L"Iniciar Duelo") : Tr(L"Waiting for Ready…", L"Esperando Listo…"),
				   LB_START, 0, SColor(255, 246, 200, 74), startEnabled, startEnabled, a, s);
	} else if(isSpectator) {
		Texto(fBody, Tr(L"Waiting for host to start the duel…", L"Esperando a que el anfitrión inicie el duelo…"),
			  irr::core::recti((int)actL, (int)actY0, (int)actR, (int)actY1), escala(SColor(180, 184, 198, 224), a), true);
	}

	// =========================================================================
	// 3) Columna Derecha: Reglas de Sala (arriba) + Chat Integrado (abajo)
	// =========================================================================
	const float rightH = bodyY1 - bodyY0;
	const float rulesH = std::floor((rightH - gapCol) * 0.46f);
	const float rulesY0 = bodyY0, rulesY1 = rulesY0 + rulesH;
	const float chatY0 = rulesY1 + gapCol, chatY1 = bodyY1;

	// ---- Panel Reglas ----
	if(!PanelVidrio(colRX0, rulesY0, colRX1, rulesY1, SColor(208, 14, 18, 30), SColor(232, 8, 11, 20), SColor(125, 126, 144, 188), 12.f, a, 0.58f)) {
		RectV(colRX0, rulesY0, colRX1, rulesY1, escala(SColor(232, 14, 18, 30), a), escala(SColor(240, 8, 11, 20), a));
		Contorno(colRX0, rulesY0, colRX1 - 1.f, rulesY1 - 1.f, 1.f, escala(SColor(125, 126, 144, 188), a));
	}
	const float padR = 14.f * s;
	Texto(fBody, Tr(L"ROOM RULES", L"REGLAS DE LA SALA"),
		  irr::core::recti((int)(colRX0 + padR), (int)(rulesY0 + 12.f * s), (int)(colRX1 - padR), (int)(rulesY0 + 28.f * s)),
		  escala(SColor(235, 240, 202, 92), a));
	Linea(colRX0 + padR, rulesY0 + 32.f * s, colRX1 - padR, rulesY0 + 32.f * s, 1.f, escala(SColor(65, 124, 142, 184), a));

	LB.rules_rect = irr::core::recti((int)(colRX0 + padR), (int)(rulesY0 + 38.f * s), (int)(colRX1 - padR), (int)(rulesY1 - 10.f * s));
	{
		struct ReglaLinea { std::wstring txt; SColor col; bool sep = false; };
		std::vector<ReglaLinea> all;
		const int wrapW = std::max(80, LB.rules_rect.getWidth() - (int)(8 * s));

		auto pushBlock = [&](const wchar_t* raw, SColor colBase, SColor colStar) {
			for(const auto& line : DividirLineasReglas(raw)) {
				if(line.find(L"====") != std::wstring::npos) {
					all.push_back({ L"", SColor(0, 0, 0, 0), true });
					continue;
				}
				const bool star = (!line.empty() && line[0] == L'*');
				const SColor c = star ? colStar : colBase;
				for(const auto& w : Envolver(fBody, line, wrapW))
					all.push_back({ w, c, false });
			}
		};
		pushBlock(g->stHostPrepRule ? g->stHostPrepRule->getText() : L"", SColor(235, 224, 232, 246), SColor(245, 118, 214, 255));
		if(g->stHostPrepRuleL && g->stHostPrepRuleL->getText()[0])
			pushBlock(g->stHostPrepRuleL->getText(), SColor(245, 246, 128, 122), SColor(245, 246, 128, 122));
		if(g->stHostPrepRuleR && g->stHostPrepRuleR->getText()[0])
			pushBlock(g->stHostPrepRuleR->getText(), SColor(240, 244, 206, 112), SColor(240, 244, 206, 112));

		const float lh = 17.5f * s;
		float totalH = 0.f;
		for(const auto& rl : all) totalH += rl.sep ? (8.f * s) : lh;
		LB.rules_max_scroll = std::max(0.f, totalH - (float)LB.rules_rect.getHeight());
		LB.rules_scroll_obj = std::clamp(LB.rules_scroll_obj, 0.f, LB.rules_max_scroll);
		LB.rules_scroll += (LB.rules_scroll_obj - LB.rules_scroll) * std::min(1.f, dt / 75.f);

		float ry = (float)LB.rules_rect.UpperLeftCorner.Y - LB.rules_scroll;
		for(const auto& rl : all) {
			const float step = rl.sep ? (8.f * s) : lh;
			if(ry + step >= (float)LB.rules_rect.UpperLeftCorner.Y && ry <= (float)LB.rules_rect.LowerRightCorner.Y) {
				if(rl.sep) {
					Linea((float)LB.rules_rect.UpperLeftCorner.X, ry + 4.f * s, (float)LB.rules_rect.LowerRightCorner.X - 6.f * s, ry + 4.f * s,
						  1.f, escala(SColor(55, 124, 142, 184), a));
				} else {
					Texto(fBody, rl.txt,
						  irr::core::recti(LB.rules_rect.UpperLeftCorner.X, (int)ry, LB.rules_rect.LowerRightCorner.X, (int)(ry + lh)),
						  escala(rl.col, a), false, &LB.rules_rect);
				}
			}
			ry += step;
		}
	}

	// ---- Panel Chat de Sala ----
	if(!PanelVidrio(colRX0, chatY0, colRX1, chatY1, SColor(208, 14, 18, 30), SColor(232, 8, 11, 20), SColor(125, 126, 144, 188), 12.f, a, 0.58f)) {
		RectV(colRX0, chatY0, colRX1, chatY1, escala(SColor(232, 14, 18, 30), a), escala(SColor(240, 8, 11, 20), a));
		Contorno(colRX0, chatY0, colRX1 - 1.f, chatY1 - 1.f, 1.f, escala(SColor(125, 126, 144, 188), a));
	}
	Texto(fBody, Tr(L"ROOM CHAT", L"CHAT DE SALA"),
		  irr::core::recti((int)(colRX0 + padR), (int)(chatY0 + 10.f * s), (int)(colRX1 - padR), (int)(chatY0 + 26.f * s)),
		  escala(SColor(230, 120, 208, 255), a));
	Linea(colRX0 + padR, chatY0 + 30.f * s, colRX1 - padR, chatY0 + 30.f * s, 1.f, escala(SColor(65, 124, 142, 184), a));

	const float chInH = 30.f * s;
	const float chInY1 = chatY1 - 10.f * s;
	const float chInY0 = chInY1 - chInH;
	const float sendW = 64.f * s;
	LB.chat_input_rect = irr::core::recti((int)(colRX0 + padR), (int)chInY0, (int)(colRX1 - padR - sendW - 6.f * s), (int)chInY1);
	const irr::core::recti rSend((int)(colRX1 - padR - sendW), (int)chInY0, (int)(colRX1 - padR), (int)chInY1);
	LB.chat_list_rect = irr::core::recti((int)(colRX0 + padR), (int)(chatY0 + 36.f * s), (int)(colRX1 - padR - 8.f * s), (int)(chInY0 - 8.f * s));

	// Render de lineas de chat con envoltura limpia
	{
		struct ChatLineDraw { std::wstring sender; std::wstring text; int kind; };
		std::vector<ChatLineDraw> lines;
		const int wrapW = std::max(80, LB.chat_list_rect.getWidth() - (int)(4 * s));
		for(const auto& item : LB.chat_items) {
			const std::wstring prefix = item.sender.empty() ? L"" : (item.sender + L": ");
			const auto wrapped = Envolver(fBody, prefix + item.body, wrapW);
			for(size_t i = 0; i < wrapped.size(); ++i) {
				if(i == 0 && !prefix.empty() && wrapped[i].size() >= prefix.size()) {
					lines.push_back({ prefix, wrapped[i].substr(prefix.size()), item.kind });
				} else {
					lines.push_back({ L"", wrapped[i], item.kind });
				}
			}
		}

		const float lh = 17.f * s;
		const float totalH = (float)lines.size() * lh;
		const float viewH = std::max(1.f, (float)LB.chat_list_rect.getHeight());
		LB.chat_max_scroll = std::max(0.f, totalH - viewH);
		if(LB.chat_stick_bottom)
			LB.chat_scroll_obj = LB.chat_max_scroll;
		LB.chat_scroll_obj = std::clamp(LB.chat_scroll_obj, 0.f, LB.chat_max_scroll);
		if(LB.chat_drag_sb)
			LB.chat_scroll = LB.chat_scroll_obj;
		else
			LB.chat_scroll += (LB.chat_scroll_obj - LB.chat_scroll) * std::min(1.f, dt / 70.f);

		if(lines.empty()) {
			Texto(fBody, Tr(L"No messages yet. Press Enter to chat.", L"Sin mensajes aún. Pulsa Enter para escribir."),
				  LB.chat_list_rect, escala(SColor(120, 154, 166, 194), a), true, &LB.chat_list_rect);
		} else {
			float y = (float)LB.chat_list_rect.UpperLeftCorner.Y - LB.chat_scroll;
			for(const auto& ln : lines) {
				if(y + lh >= (float)LB.chat_list_rect.UpperLeftCorner.Y && y <= (float)LB.chat_list_rect.LowerRightCorner.Y) {
					float tx = (float)LB.chat_list_rect.UpperLeftCorner.X;
					if(!ln.sender.empty()) {
						SColor sc = SColor(255, 114, 212, 255);
						if(ln.kind == 1) sc = SColor(255, 246, 208, 96);
						else if(ln.kind == 2) sc = SColor(255, 178, 198, 248);
						else if(ln.kind == 3) sc = SColor(255, 246, 124, 122);
						const float sw = (float)AnchoTexto(fBody, ln.sender);
						Texto(fBody, ln.sender, irr::core::recti((int)tx, (int)y, (int)(tx + sw + 4.f), (int)(y + lh)), escala(sc, a), false, &LB.chat_list_rect);
						tx += sw;
					}
					const SColor bc = (ln.kind == 0) ? SColor(225, 134, 212, 246) : SColor(242, 232, 238, 248);
					Texto(fBody, ln.text, irr::core::recti((int)tx, (int)y, LB.chat_list_rect.LowerRightCorner.X, (int)(y + lh)), escala(bc, a), false, &LB.chat_list_rect);
				}
				y += lh;
			}
		}

		if(LB.chat_max_scroll > 1.f) {
			const float sbx = colRX1 - padR - 2.f * s;
			const float sy0 = (float)LB.chat_list_rect.UpperLeftCorner.Y;
			const float sy1 = (float)LB.chat_list_rect.LowerRightCorner.Y;
			LB.chat_sb_track = irr::core::recti((int)(sbx - 7.f * s), (int)sy0, (int)(sbx + 7.f * s), (int)sy1);
			const float th = std::max(1.f, sy1 - sy0);
			const float thumbH = std::max(20.f * s, th * viewH / std::max(1.f, totalH));
			const float thumbY = sy0 + (th - thumbH) * (LB.chat_scroll / LB.chat_max_scroll);
			RectV(sbx - 1.5f, sy0, sbx + 1.5f, sy1, SColor(65, 150, 165, 195), SColor(65, 150, 165, 195));
			PillSDF(sbx - 2.f, thumbY, sbx + 2.f, thumbY + thumbH,
					SColor(225, 118, 206, 255), SColor(225, 76, 154, 218), SColor(180, 180, 232, 255), 2.f, 0.7f, 0.25f, a);
		} else {
			LB.chat_sb_track = irr::core::recti();
			LB.chat_drag_sb = false;
		}
	}

	// Caja de texto del chat + boton Enviar
	LB.botones.push_back({ LB.chat_input_rect, LB_CHAT_INPUT, 0, true });
	const SColor inRim = LB.chat_focused ? SColor(215, 118, 208, 255) : SColor(92, 116, 136, 178);
	if(!PillSDF((float)LB.chat_input_rect.UpperLeftCorner.X, chInY0, (float)LB.chat_input_rect.LowerRightCorner.X, chInY1,
				SColor(232, 9, 12, 22), SColor(240, 13, 17, 29), inRim, 7.f * s, 1.f, LB.chat_focused ? 0.3f : 0.14f, a))
		RectV((float)LB.chat_input_rect.UpperLeftCorner.X, chInY0, (float)LB.chat_input_rect.LowerRightCorner.X, chInY1, SColor(232, 9, 12, 22), SColor(240, 13, 17, 29));

	const irr::core::recti rChTxt(LB.chat_input_rect.UpperLeftCorner.X + (int)(10 * s), (int)chInY0,
								  LB.chat_input_rect.LowerRightCorner.X - (int)(8 * s), (int)chInY1);
	if(LB.chat_input.empty()) {
		Texto(fBody, LB.chat_focused ? Tr(L"Type a message…", L"Escribe un mensaje…") : Tr(L"Press Enter to chat…", L"Pulsa Enter para chatear…"),
			  rChTxt, escala(SColor(125, 154, 168, 196), a), false, &rChTxt);
	} else {
		if(LB.chat_select_all && LB.chat_focused) {
			const float sw = std::min((float)rChTxt.getWidth(), (float)AnchoTexto(fBody, LB.chat_input));
			RectV((float)rChTxt.UpperLeftCorner.X, chInY0 + 5.f * s, (float)rChTxt.UpperLeftCorner.X + sw, chInY1 - 5.f * s,
				  escala(SColor(85, 118, 208, 255), a), escala(SColor(85, 118, 208, 255), a));
		}
		Texto(fBody, LB.chat_input, rChTxt, escala(SColor(255, 242, 246, 254), a), false, &rChTxt);
	}
	if(LB.chat_focused && std::fmod(LB.chat_caret_t, 1000.f) < 550.f) {
		const size_t cpos = std::min(LB.chat_caret, LB.chat_input.size());
		const float cx = (float)rChTxt.UpperLeftCorner.X + (float)AnchoTexto(fBody, LB.chat_input.substr(0, cpos));
		if(cx <= (float)rChTxt.LowerRightCorner.X + 2.f)
			Linea(cx, chInY0 + 6.f * s, cx, chInY1 - 6.f * s, std::max(1.5f, 1.5f * s), escala(SColor(255, 136, 218, 255), a));
	}

	BotonLobby(rSend, Tr(L"Send", L"Enviar"), LB_CHAT_SEND, 0, SColor(255, 92, 198, 255),
			   false, !LB.chat_input.empty(), a, s, !LB.chat_input.empty());
}

void DrawLobbyOverlay() {
	auto g = mainGame;
	if(!g) return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const float s = std::max(0.75f, (float)g->driver->getScreenSize().Height / 640.f);
	LB.mouse = g->device->getCursorControl()->getPosition();

	if(IsLobbyActive())
		DibujarDropdownMazos(dt, s);
	DibujarModalContrasena(dt, s);
}

bool LobbyEvent(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g) return false;
	if(IsSettingsOpen() || IsFileSaveOpen())
		return false;

	// 1) Modal de Contrasena de Sala (prioridad sobre Buscador de Servidores)
	if(IsRoomPasswordOpen()) {
		if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
			if(!ev.KeyInput.PressedDown)
				return true;
			const auto k = ev.KeyInput.Key;
			if(k == irr::KEY_ESCAPE) {
				SonidoMomento("boton_raton");
				CancelarContrasenaSala();
				return true;
			}
			if(k == irr::KEY_RETURN) {
				SonidoMomento("boton_raton");
				ConfirmarContrasenaSala();
				return true;
			}
			ManejarTeclaTexto(ev, LB.pw_text, LB.pw_caret, LB.pw_select_all, LB.pw_caret_t, ROOM_PW_MAX);
			return true;
		}
		if(ev.EventType == irr::EET_MOUSE_INPUT_EVENT) {
			LB.mouse.set(ev.MouseInput.X, ev.MouseInput.Y);
			if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
				if(LB.pw_eye_rect.isPointInside(LB.mouse)) {
					LB.pw_reveal = !LB.pw_reveal;
					SonidoMomento("clic");
					return true;
				}
				if(LB.pw_ok_rect.isPointInside(LB.mouse)) {
					SonidoMomento("boton_raton");
					ConfirmarContrasenaSala();
					return true;
				}
				if(LB.pw_cancel_rect.isPointInside(LB.mouse) || !LB.pw_modal_rect.isPointInside(LB.mouse)) {
					SonidoMomento("boton_raton");
					CancelarContrasenaSala();
					return true;
				}
				if(LB.pw_input_rect.isPointInside(LB.mouse)) {
					LB.pw_select_all = false;
					LB.pw_caret = LB.pw_text.size();
					LB.pw_caret_t = 0.f;
				}
				return true;
			}
			return true;
		}
		return false;
	}

	// 2) Lobby / Sala de espera (wHostPrepare)
	if(!IsLobbyActive())
		return false;
	// Dejar pasar eventos a dialogos nativos secundarios si estuvieran abiertos encima (ej. wMessage o gBot)
	if((g->wMessage && g->wMessage->isVisible()) || (g->gBot.window && g->gBot.window->isVisible()))
		return false;

	const float s = std::max(0.75f, (float)g->driver->getScreenSize().Height / 640.f);

	// Teclado
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
		if(!ev.KeyInput.PressedDown)
			return LB.chat_focused || LB.deck_open;
		const auto k = ev.KeyInput.Key;
		if(k == irr::KEY_ESCAPE) {
			if(LB.deck_open) {
				LB.deck_open = false;
				LB.deck_filter.clear();
				return true;
			}
			if(LB.chat_focused) {
				LB.chat_focused = false;
				return true;
			}
			return true;
		}
		if(LB.deck_open) {
			if(k == irr::KEY_BACK) {
				if(!LB.deck_filter.empty()) { LB.deck_filter.pop_back(); LB.deck_scroll_obj = 0.f; }
				return true;
			}
			if(k == irr::KEY_RETURN) {
				ReconstruirIndiceMazos();
				if(!LB.deck_indices.empty() && g->cbDeckSelect) {
					g->cbDeckSelect->setSelected(LB.deck_indices[0]);
					SonidoMomento("clic");
				}
				LB.deck_open = false;
				LB.deck_filter.clear();
				return true;
			}
			if(!ev.KeyInput.Control && ev.KeyInput.Char >= 0x20 && ev.KeyInput.Char != 0x7F) {
				if(LB.deck_filter.size() < 40) {
					LB.deck_filter.push_back(ev.KeyInput.Char);
					LB.deck_scroll_obj = 0.f;
				}
				return true;
			}
			return true;
		}
		if(k == irr::KEY_RETURN) {
			if(!LB.chat_focused) {
				LB.chat_focused = true;
				LB.chat_caret = LB.chat_input.size();
				LB.chat_caret_t = 0.f;
				return true;
			}
			EnviarChatSala();
			return true;
		}
		if(LB.chat_focused) {
			ManejarTeclaTexto(ev, LB.chat_input, LB.chat_caret, LB.chat_select_all, LB.chat_caret_t, LOBBY_CHAT_MAX);
			return true;
		}
		return false;
	}

	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;

	LB.mouse.set(ev.MouseInput.X, ev.MouseInput.Y);
	const auto mEv = ev.MouseInput.Event;

	// Arrastre de barras de scroll
	if(mEv == irr::EMIE_LMOUSE_LEFT_UP) {
		if(LB.deck_drag_sb || LB.chat_drag_sb) {
			LB.deck_drag_sb = false;
			LB.chat_drag_sb = false;
			return true;
		}
	}
	if(mEv == irr::EMIE_MOUSE_MOVED) {
		if(LB.deck_drag_sb && LB.deck_max_scroll > 0.f) {
			const float t0 = (float)LB.deck_sb_track.UpperLeftCorner.Y;
			const float th = std::max(1.f, (float)LB.deck_sb_track.getHeight());
			LB.deck_scroll_obj = clamp01(((float)LB.mouse.Y - t0) / th) * LB.deck_max_scroll;
			return true;
		}
		if(LB.chat_drag_sb && LB.chat_max_scroll > 0.f) {
			const float t0 = (float)LB.chat_sb_track.UpperLeftCorner.Y;
			const float th = std::max(1.f, (float)LB.chat_sb_track.getHeight());
			LB.chat_scroll_obj = clamp01(((float)LB.mouse.Y - t0) / th) * LB.chat_max_scroll;
			LB.chat_stick_bottom = (LB.chat_max_scroll - LB.chat_scroll_obj) < 6.f;
			return true;
		}
		return true;
	}

	// Interaccion con dropdown de mazos abierto
	if(LB.deck_open) {
		if(mEv == irr::EMIE_MOUSE_WHEEL) {
			if(LB.deck_pop_rect.isPointInside(LB.mouse) && LB.deck_max_scroll > 0.f) {
				const float d = std::clamp(ev.MouseInput.Wheel, -2.5f, 2.5f);
				LB.deck_scroll_obj = std::clamp(LB.deck_scroll_obj - d * 42.f * s, 0.f, LB.deck_max_scroll);
			}
			return true;
		}
		if(mEv == irr::EMIE_LMOUSE_PRESSED_DOWN) {
			if(LB.deck_max_scroll > 0.f && LB.deck_sb_track.isPointInside(LB.mouse)) {
				LB.deck_drag_sb = true;
				return true;
			}
			if(!LB.deck_pop_rect.isPointInside(LB.mouse)) {
				LB.deck_open = false;
				LB.deck_filter.clear();
				return true;
			}
			const float pad = 8.f * s, searchH = 30.f * s, rowH = 27.f * s;
			const float ly0 = (float)LB.deck_pop_rect.UpperLeftCorner.Y + pad + searchH + 6.f * s;
			if((float)LB.mouse.Y >= ly0) {
				const int idx = (int)(((float)LB.mouse.Y - ly0 + LB.deck_scroll) / rowH);
				if(idx >= 0 && idx < (int)LB.deck_indices.size() && g->cbDeckSelect) {
					g->cbDeckSelect->setSelected(LB.deck_indices[(size_t)idx]);
					SonidoMomento("clic");
					LB.deck_open = false;
					LB.deck_filter.clear();
				}
			}
			return true;
		}
		return true;
	}

	// Rueda del raton sobre Reglas o Chat de sala
	if(mEv == irr::EMIE_MOUSE_WHEEL) {
		const float d = std::clamp(ev.MouseInput.Wheel, -2.5f, 2.5f);
		if(LB.rules_rect.isPointInside(LB.mouse) && LB.rules_max_scroll > 0.f) {
			LB.rules_scroll_obj = std::clamp(LB.rules_scroll_obj - d * 40.f * s, 0.f, LB.rules_max_scroll);
			return true;
		}
		if(LB.chat_list_rect.isPointInside(LB.mouse) && LB.chat_max_scroll > 0.f) {
			LB.chat_scroll_obj = std::clamp(LB.chat_scroll_obj - d * 40.f * s, 0.f, LB.chat_max_scroll);
			LB.chat_stick_bottom = (LB.chat_max_scroll - LB.chat_scroll_obj) < 6.f;
			return true;
		}
		return true;
	}

	// Clic izquierdo en botones del Lobby
	if(mEv == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		if(LB.chat_max_scroll > 0.f && LB.chat_sb_track.isPointInside(LB.mouse)) {
			LB.chat_drag_sb = true;
			return true;
		}
		LB.chat_focused = LB.chat_input_rect.isPointInside(LB.mouse);
		if(LB.chat_focused) {
			LB.chat_select_all = false;
			LB.chat_caret = LB.chat_input.size();
			LB.chat_caret_t = 0.f;
			return true;
		}
		for(const auto& b : LB.botones) {
			if(!b.enabled || !b.rect.isPointInside(LB.mouse))
				continue;
			switch(b.id) {
			case LB_LEAVE:
				SonidoMomento("boton_raton");
				GUIUtils::ClickButton(g->device, g->btnHostPrepCancel);
				return true;
			case LB_TO_DUELIST:
				SonidoMomento("clic");
				GUIUtils::ClickButton(g->device, g->btnHostPrepDuelist);
				return true;
			case LB_TO_OBSERVER:
				SonidoMomento("clic");
				GUIUtils::ClickButton(g->device, g->btnHostPrepOB);
				return true;
			case LB_SETTINGS:
				SonidoMomento("clic");
				if(g->gSettings.window) {
					g->gSettings.window->setVisible(true);
					g->ShowElement(g->gSettings.window);
				}
				return true;
			case LB_KICK:
				if(b.param >= 0 && b.param < 6 && g->btnHostPrepKick[b.param]) {
					SonidoMomento("clic");
					GUIUtils::ClickButton(g->device, g->btnHostPrepKick[b.param]);
				}
				return true;
			case LB_DECK_DROP:
				SonidoMomento("clic");
				LB.deck_open = true;
				LB.deck_filter.clear();
				LB.deck_scroll = LB.deck_scroll_obj = 0.f;
				return true;
			case LB_READY:
				SonidoMomento("confirmar");
				GUIUtils::ClickButton(g->device, g->btnHostPrepReady);
				return true;
			case LB_NOT_READY:
				SonidoMomento("boton_raton");
				GUIUtils::ClickButton(g->device, g->btnHostPrepNotReady);
				return true;
			case LB_START:
				SonidoMomento("confirmar");
				GUIUtils::ClickButton(g->device, g->btnHostPrepStart);
				return true;
			case LB_WINDBOT:
				SonidoMomento("clic");
				GUIUtils::ClickButton(g->device, g->btnHostPrepWindBot);
				return true;
			case LB_CHAT_SEND:
				SonidoMomento("clic");
				EnviarChatSala();
				return true;
			default:
				break;
			}
		}
		return true;
	}

	return true;
}

} // namespace fino
} // namespace ygo

#include "../fino_internal.h"
#include "duelclient.h"
#include "bufferio.h"
#include "utils.h"

namespace ygo {
namespace fino {
namespace {

enum class ChatSenderKind {
	SELF,
	OPPONENT,
	SYSTEM,
	OTHER
};

struct ChatEntry {
	std::wstring raw;
	std::wstring sender;
	std::wstring body;
	ChatSenderKind kind = ChatSenderKind::OTHER;
	float arrivedAt = 0.f; // TiempoSegundos()
};

struct DuelChatUI {
	bool visible = true;      // Siempre activo estilo LoL; el boton del dock alterna visibilidad
	bool typing = false;      // true cuando la barra de escritura tiene el foco
	float chrome_a = 0.f;     // 0 = pasivo (solo mensajes recientes con fade), 1 = marco Glassmorphism completo
	bool hovered = false;

	// Posicion y tamano normalizados (0..1) — esquina inferior izquierda compacta (debajo del panel de carta y a la izquierda del Extra Deck)
	float nx = 0.006f;
	float ny = 0.806f;
	float nw = 0.194f;
	float nh = 0.184f;

	// Interaccion de arrastre / redimensionamiento
	bool dragging = false;
	irr::core::vector2di drag_off{ 0, 0 };
	int resizing = 0;         // 0=ninguno, 1=esquina sup-der, 2=esquina inf-der
	irr::core::vector2di resize_start_mouse{ 0, 0 };
	irr::core::recti resize_start_rect;
	float last_header_click_t = -10.f;

	// Historial sincronizado desde mainGame->lstChat
	std::vector<ChatEntry> entries;
	size_t synced_count = 0;
	std::wstring last_synced_tail;

	// Scroll suave del historial
	float scroll = 0.f;
	float scroll_obj = 0.f;
	float max_scroll = 0.f;
	float view_h = 80.f;
	bool stick_bottom = true;
	bool dragging_scroll = false;

	// Entrada de texto propia (Unicode + cursor + pegado)
	std::wstring input;
	size_t caret = 0;
	bool select_all = false;
	float caret_blink_t = 0.f;

	// Geometria del ultimo frame para hit-testing
	irr::core::recti box_rect;
	irr::core::recti header_rect;
	irr::core::recti list_rect;
	irr::core::recti input_rect;
	irr::core::recti clear_rect;
	irr::core::recti hide_rect;
	irr::core::recti grip_tr_rect;
	irr::core::recti grip_br_rect;
	irr::core::recti scroll_track;
	irr::core::recti jump_bot_rect;
	irr::core::recti ghost_pill_rect;
} CH;

constexpr float CHAT_HOLD_SEC = 9.0f;
constexpr float CHAT_FADE_SEC = 2.5f;
constexpr size_t CHAT_MAX_LEN = 220;

} // namespace

bool HayModalSobrePanelDuelo() {
	auto g = mainGame;
	if(!g)
		return false;
	auto vis = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	return vis(g->wQuery) || vis(g->wOptions) || vis(g->wCardSelect) || vis(g->wCardDisplay) ||
		   vis(g->wPosSelect) || vis(g->wHand) || vis(g->wFTSelect) || vis(g->wMessage) ||
		   vis(g->wANNumber) || vis(g->wANCard) || vis(g->wANAttribute) || vis(g->wANRace) ||
		   vis(g->wFileSave) || vis(g->gSettings.window);
}

namespace {

bool ChatSoloLectura() {
	auto g = mainGame;
	if(!g)
		return true;
	return g->dInfo.isReplay || g->dInfo.isSingleMode || g->dInfo.isHandTest;
}

ChatSenderKind ClasificarRemitente(const std::wstring& sender) {
	auto g = mainGame;
	if(sender.empty())
		return ChatSenderKind::SYSTEM;
	if(sender == L"System" || sender == L"Sistema" || sender == L"Debug" ||
	   sender == gDataManager->GetSysString(1439) || sender == gDataManager->GetSysString(1440))
		return ChatSenderKind::SYSTEM;
	if(g) {
		for(const auto& n : g->dInfo.selfnames) {
			if(!n.empty() && n == sender)
				return ChatSenderKind::SELF;
		}
		for(const auto& n : g->dInfo.opponames) {
			if(!n.empty() && n == sender)
				return ChatSenderKind::OPPONENT;
		}
		if(gGameConfig && !gGameConfig->nickname.empty() && gGameConfig->nickname == sender)
			return ChatSenderKind::SELF;
	}
	return ChatSenderKind::OTHER;
}

ChatEntry ParsearLineaChat(const std::wstring& line, float nowSec) {
	ChatEntry e;
	e.raw = line;
	e.arrivedAt = nowSec;
	const size_t colon = line.find(L": ");
	if(colon != std::wstring::npos && colon > 0 && colon < 40) {
		e.sender = line.substr(0, colon);
		e.body = line.substr(colon + 2);
		e.kind = ClasificarRemitente(e.sender);
	} else {
		e.sender.clear();
		e.body = line;
		e.kind = ChatSenderKind::SYSTEM;
	}
	return e;
}

void SincronizarMensajesChat() {
	auto g = mainGame;
	if(!g || !g->lstChat)
		return;
	const size_t total = (size_t)g->lstChat->getItemCount();
	if(total == 0) {
		if(!CH.entries.empty()) {
			CH.entries.clear();
			CH.synced_count = 0;
			CH.last_synced_tail.clear();
			CH.scroll = CH.scroll_obj = CH.max_scroll = 0.f;
			CH.stick_bottom = true;
		}
		return;
	}
	const std::wstring curTail = g->lstChat->getListItem((irr::u32)(total - 1))
		? std::wstring(g->lstChat->getListItem((irr::u32)(total - 1)))
		: L"";

	// Si se limpio o reconstruyo lstChat con menos elementos, re-sincronizar completo
	const bool resetNeeded = (total < CH.synced_count) ||
		(total == CH.synced_count && curTail != CH.last_synced_tail);

	const float nowSec = TiempoSegundos();
	if(resetNeeded) {
		CH.entries.clear();
		CH.entries.reserve(total);
		for(size_t i = 0; i < total; ++i) {
			const wchar_t* s = g->lstChat->getListItem((irr::u32)i);
			// Marcar historico previo como ya expirado en pasivo salvo los ultimos 3
			const float stamp = (i + 3 >= total) ? nowSec : (nowSec - CHAT_HOLD_SEC - CHAT_FADE_SEC - 1.f);
			CH.entries.push_back(ParsearLineaChat(s ? std::wstring(s) : L"", stamp));
		}
		CH.synced_count = total;
		CH.last_synced_tail = curTail;
		CH.stick_bottom = true;
		return;
	}

	if(total > CH.synced_count) {
		for(size_t i = CH.synced_count; i < total; ++i) {
			const wchar_t* s = g->lstChat->getListItem((irr::u32)i);
			CH.entries.push_back(ParsearLineaChat(s ? std::wstring(s) : L"", nowSec));
		}
		CH.synced_count = total;
		CH.last_synced_tail = curTail;
	}
}

irr::core::recti CalcularRectChat(float W, float H, float s) {
	const float minW = 166.f * s, maxW = std::min(W * 0.62f, 560.f * s);
	const float minH = 90.f * s, maxH = std::min(H * 0.68f, 430.f * s);
	const float bw = std::max(minW, std::min(maxW, CH.nw * W));
	const float bh = std::max(minH, std::min(maxH, CH.nh * H));
	const float marginX = 6.f * s;
	const float minY = 54.f * s;
	const float maxY = H - 6.f * s - bh;
	const float bx = std::max(marginX, std::min(W - marginX - bw, CH.nx * W));
	const float by = std::max(minY, std::min(maxY, CH.ny * H));
	return irr::core::recti((int)bx, (int)by, (int)(bx + bw), (int)(by + bh));
}

void GuardarRectEnNormalizado(const irr::core::recti& r, float W, float H) {
	if(W < 2.f || H < 2.f)
		return;
	CH.nx = (float)r.UpperLeftCorner.X / W;
	CH.ny = (float)r.UpperLeftCorner.Y / H;
	CH.nw = (float)r.getWidth() / W;
	CH.nh = (float)r.getHeight() / H;
}

void RestaurarGeometriaChatDefecto() {
	CH.nx = 0.006f;
	CH.ny = 0.806f;
	CH.nw = 0.194f;
	CH.nh = 0.184f;
}

void EnviarMensajeChatActual() {
	auto g = mainGame;
	if(!g)
		return;
	// Recortar espacios extremos
	size_t ini = 0, fin = CH.input.size();
	while(ini < fin && (CH.input[ini] == L' ' || CH.input[ini] == L'\t')) ++ini;
	while(fin > ini && (CH.input[fin - 1] == L' ' || CH.input[fin - 1] == L'\t')) --fin;
	if(fin > ini && !ChatSoloLectura()) {
		const std::wstring msg = CH.input.substr(ini, fin - ini);
		uint16_t msgbuf[256];
		const int len = BufferIO::EncodeUTF16(msg, msgbuf, 256);
		if(len > 0)
			DuelClient::SendBufferToServer(CTOS_CHAT, msgbuf, (size_t)len * sizeof(uint16_t));
	}
	CH.input.clear();
	CH.caret = 0;
	CH.select_all = false;
	CH.typing = false;
	CH.stick_bottom = true;
}

void BorrarHistorialChat() {
	if(mainGame && mainGame->lstChat)
		mainGame->lstChat->clear();
	CH.entries.clear();
	CH.synced_count = 0;
	CH.last_synced_tail.clear();
	CH.scroll = CH.scroll_obj = CH.max_scroll = 0.f;
	CH.stick_bottom = true;
}

SColor ColorRemitente(ChatSenderKind k, irr::u32 alpha) {
	switch(k) {
	case ChatSenderKind::SELF:     return SColor(alpha, 246, 208, 96);  // oro
	case ChatSenderKind::OPPONENT: return SColor(alpha, 248, 120, 124); // carmesi suave
	case ChatSenderKind::SYSTEM:   return SColor(alpha, 108, 206, 250); // cian
	default:                       return SColor(alpha, 182, 164, 248); // lavanda
	}
}

struct RenderedChatLine {
	std::wstring sender;
	std::wstring text;
	ChatSenderKind kind;
	float arrivedAt;
	bool firstOfMsg;
};

} // namespace

bool ChatVisible() {
	return CH.visible;
}

void AlternarChatVisible() {
	CH.visible = !CH.visible;
	if(!CH.visible) {
		CH.typing = false;
		CH.dragging = false;
		CH.resizing = 0;
		CH.dragging_scroll = false;
	}
}

bool ChatCapturandoTeclado() {
	return mainGame && mainGame->dInfo.isInDuel && !mainGame->is_building && CH.visible && CH.typing;
}

void ReiniciarChatDuelo() {
	CH.typing = false;
	CH.dragging = false;
	CH.resizing = 0;
	CH.dragging_scroll = false;
	CH.input.clear();
	CH.caret = 0;
	CH.select_all = false;
	CH.entries.clear();
	CH.synced_count = 0;
	CH.last_synced_tail.clear();
	CH.scroll = CH.scroll_obj = CH.max_scroll = 0.f;
	CH.stick_bottom = true;
	CH.chrome_a = 0.f;
}

void DibujarChatDuelo(float dt) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building)
		return;

	// Ocultar la barra legacy gris de chat de EDOPro durante el duelo
	OcultarOriginal(g->wChat);
	SincronizarMensajesChat();

	if(!CH.visible)
		return;

	FuentesHUD();
	FuentesPanel();
	auto* fMsg = fMini ? fMini : fTexto;
	if(!fMsg)
		return;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const auto raton = g->device->getCursorControl()->getPosition();
	const bool modalAbierto = HayModalSobrePanelDuelo();

	CH.box_rect = CalcularRectChat(W, H, s);
	const float x0 = (float)CH.box_rect.UpperLeftCorner.X;
	const float y0 = (float)CH.box_rect.UpperLeftCorner.Y;
	const float x1 = (float)CH.box_rect.LowerRightCorner.X;
	const float y1 = (float)CH.box_rect.LowerRightCorner.Y;
	const float bw = x1 - x0;

	const float headerH = 21.f * s;
	const float inputH = 23.f * s;
	const float padX = 8.f * s;
	const float sbW = 10.f * s;

	CH.header_rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)(y0 + headerH));
	CH.input_rect = irr::core::recti((int)(x0 + 6.f * s), (int)(y1 - inputH - 5.f * s), (int)(x1 - 6.f * s), (int)(y1 - 5.f * s));
	CH.list_rect = irr::core::recti((int)(x0 + padX), (int)(y0 + headerH + 3.f * s), (int)(x1 - padX - sbW), (int)(CH.input_rect.UpperLeftCorner.Y - 4.f * s));
	CH.grip_tr_rect = irr::core::recti((int)(x1 - 16.f * s), (int)y0, (int)x1, (int)(y0 + 16.f * s));
	CH.grip_br_rect = irr::core::recti((int)(x1 - 15.f * s), (int)(y1 - 15.f * s), (int)x1, (int)y1);
	CH.hide_rect = irr::core::recti((int)(x1 - 35.f * s), (int)(y0 + 2.f * s), (int)(x1 - 18.f * s), (int)(y0 + headerH - 2.f * s));
	CH.clear_rect = irr::core::recti((int)(x1 - 76.f * s), (int)(y0 + 2.f * s), (int)(x1 - 38.f * s), (int)(y0 + headerH - 2.f * s));
	CH.ghost_pill_rect = irr::core::recti((int)x0, (int)(y1 - 22.f * s), (int)(x0 + 104.f * s), (int)y1);

	CH.hovered = !modalAbierto && (CH.box_rect.isPointInside(raton) || CH.ghost_pill_rect.isPointInside(raton));
	const bool interactivo = CH.hovered || CH.typing || CH.dragging || CH.resizing != 0 || CH.dragging_scroll;
	CH.chrome_a = clamp01(CH.chrome_a + (interactivo ? dt / 130.f : -dt / 340.f));
	const float ca = easeOutCubic(CH.chrome_a);
	const float nowSec = TiempoSegundos();
	if(CH.typing)
		CH.caret_blink_t += dt / 1000.f;

	// 1) Preparar lineas envueltas para el ancho actual del chat
	const int wrapW = std::max(80, CH.list_rect.getWidth() - 4);
	std::vector<RenderedChatLine> lines;
	lines.reserve(CH.entries.size() * 2);
	for(const auto& e : CH.entries) {
		const std::wstring full = e.sender.empty() ? e.body : (e.sender + L": " + e.body);
		const auto wrapped = Envolver(fMsg, full, wrapW);
		for(size_t li = 0; li < wrapped.size(); ++li) {
			RenderedChatLine rl{};
			rl.kind = e.kind;
			rl.arrivedAt = e.arrivedAt;
			rl.firstOfMsg = (li == 0 && !e.sender.empty());
			if(rl.firstOfMsg) {
				const std::wstring pref = e.sender + L": ";
				if(wrapped[li].rfind(pref, 0) == 0) {
					rl.sender = e.sender + L": ";
					rl.text = wrapped[li].substr(pref.size());
				} else {
					rl.firstOfMsg = false;
					rl.text = wrapped[li];
				}
			} else {
				rl.text = wrapped[li];
			}
			lines.push_back(std::move(rl));
		}
	}

	const float lh = std::max(15.f * s, (float)fMsg->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.15f);
	const float totalH = (float)lines.size() * lh;
	CH.view_h = std::max(20.f, (float)CH.list_rect.getHeight());
	CH.max_scroll = std::max(0.f, totalH - CH.view_h);
	if(CH.stick_bottom)
		CH.scroll_obj = CH.max_scroll;
	CH.scroll_obj = std::max(0.f, std::min(CH.scroll_obj, CH.max_scroll));
	if(CH.dragging_scroll)
		CH.scroll = CH.scroll_obj;
	else
		CH.scroll += (CH.scroll_obj - CH.scroll) * std::min(1.f, dt / 65.f);

	// Comprobar si hay mensajes recientes visibles en modo pasivo
	bool hayReciente = false;
	for(const auto& e : CH.entries) {
		if(nowSec - e.arrivedAt < CHAT_HOLD_SEC + CHAT_FADE_SEC) {
			hayReciente = true;
			break;
		}
	}

	// 2) En modo pasivo sin mensajes recientes: micro-pastilla discreta en la esquina (estilo LoL minimal)
	if(ca < 0.02f && !hayReciente) {
		if(!modalAbierto) {
			const float gx0 = (float)CH.ghost_pill_rect.UpperLeftCorner.X;
			const float gy0 = (float)CH.ghost_pill_rect.UpperLeftCorner.Y;
			const float gx1 = (float)CH.ghost_pill_rect.LowerRightCorner.X;
			const float gy1 = (float)CH.ghost_pill_rect.LowerRightCorner.Y;
			if(!PillSDF(gx0, gy0, gx1, gy1, SColor(86, 12, 16, 26), SColor(108, 8, 10, 18), SColor(75, 118, 178, 162), 9.f * s, std::max(1.f, s), 0.25f, 0.85f))
				RectV(gx0, gy0, gx1, gy1, SColor(95, 12, 16, 26), SColor(115, 8, 10, 18));
			IconoAtlas(34, gx0 + 14.f * s, (gy0 + gy1) * 0.5f, 13.f * s, SColor(165, 126, 214, 176));
			Texto(fMsg, Tr(L"Chat [Enter]", L"Chat [Enter]"),
				  irr::core::recti((int)(gx0 + 25.f * s), (int)gy0, (int)(gx1 - 6.f * s), (int)gy1),
				  SColor(155, 198, 212, 232), false);
		}
		return;
	}

	// 3) Marco Glassmorphism completo (solo cuando ca > 0.02: hover, escribiendo, arrastrando o redimensionando)
	if(ca > 0.02f) {
		const SColor bdrCol = CH.typing
			? SColor((irr::u32)(225 * ca), 240, 196, 80)
			: SColor((irr::u32)(165 * ca), 84, 206, 158);
		if(!PanelVidrio(x0, y0, x1, y1, SColor(172, 12, 16, 28), SColor(208, 7, 10, 18), bdrCol, 11.f, ca, 0.88f)) {
			RectV(x0, y0, x1, y1, SColor((irr::u32)(215 * ca), 12, 16, 28), SColor((irr::u32)(230 * ca), 7, 10, 18));
			Contorno(x0, y0, x1 - 1, y1 - 1, 1, bdrCol);
		}

		// Cabecera arrastrable
		const float hy1 = y0 + headerH;
		RectH(x0 + 10.f * s, hy1, x1 - 10.f * s, hy1 + 1.f, SColor((irr::u32)(95 * ca), 120, 196, 172), SColor((irr::u32)(20 * ca), 120, 196, 172));
		IconoAtlas(34, x0 + 15.f * s, y0 + headerH * 0.5f, 13.f * s, SColor((irr::u32)(235 * ca), 98, 218, 168));
		const std::wstring hdrTxt = (bw < 215.f * s)
			? (CH.typing ? Tr(L"Chat · …", L"Chat · …") : Tr(L"Chat", L"Chat"))
			: (CH.typing ? Tr(L"Duel Chat  ·  Typing", L"Chat de Duelo  ·  Escribiendo") : Tr(L"Duel Chat", L"Chat de Duelo"));
		Texto(fMsg, hdrTxt,
			  irr::core::recti((int)(x0 + 26.f * s), (int)y0, (int)(CH.clear_rect.UpperLeftCorner.X - 4.f * s), (int)hy1),
			  SColor((irr::u32)(235 * ca), 226, 236, 248), false, &CH.header_rect);

		// Boton Limpiar historial
		const bool hovClr = CH.clear_rect.isPointInside(raton);
		if(!PillSDF((float)CH.clear_rect.UpperLeftCorner.X, (float)CH.clear_rect.UpperLeftCorner.Y,
					(float)CH.clear_rect.LowerRightCorner.X, (float)CH.clear_rect.LowerRightCorner.Y,
					hovClr ? SColor(185, 52, 60, 84) : SColor(110, 26, 32, 48),
					hovClr ? SColor(200, 34, 40, 58) : SColor(130, 18, 22, 34),
					hovClr ? SColor(205, 195, 208, 234) : SColor(80, 140, 156, 188), 6.f * s, std::max(1.f, s), 0.30f, ca))
			RectV((float)CH.clear_rect.UpperLeftCorner.X, (float)CH.clear_rect.UpperLeftCorner.Y,
				  (float)CH.clear_rect.LowerRightCorner.X, (float)CH.clear_rect.LowerRightCorner.Y, SColor((irr::u32)(140 * ca), 26, 32, 48), SColor((irr::u32)(160 * ca), 18, 22, 34));
		Texto(fMsg, Tr(L"Clear", L"Limpiar"), CH.clear_rect, SColor((irr::u32)((hovClr ? 250 : 195) * ca), 216, 224, 240), true);

		// Boton Ocultar (X)
		const bool hovHide = CH.hide_rect.isPointInside(raton);
		if(!PillSDF((float)CH.hide_rect.UpperLeftCorner.X, (float)CH.hide_rect.UpperLeftCorner.Y,
					(float)CH.hide_rect.LowerRightCorner.X, (float)CH.hide_rect.LowerRightCorner.Y,
					hovHide ? SColor(195, 196, 62, 76) : SColor(110, 26, 32, 48),
					hovHide ? SColor(210, 142, 38, 48) : SColor(130, 18, 22, 34),
					hovHide ? SColor(235, 248, 128, 140) : SColor(80, 140, 156, 188), 6.f * s, std::max(1.f, s), 0.30f, ca))
			RectV((float)CH.hide_rect.UpperLeftCorner.X, (float)CH.hide_rect.UpperLeftCorner.Y,
				  (float)CH.hide_rect.LowerRightCorner.X, (float)CH.hide_rect.LowerRightCorner.Y, SColor((irr::u32)(140 * ca), 26, 32, 48), SColor((irr::u32)(160 * ca), 18, 22, 34));
		Texto(fMsg, L"×", CH.hide_rect, SColor((irr::u32)((hovHide ? 255 : 210) * ca), 236, 240, 248), true);

		// Indicadores visuales de redimensionamiento (esquina sup-der e inf-der)
		const bool hovTR = CH.resizing == 1 || CH.grip_tr_rect.isPointInside(raton);
		const bool hovBR = CH.resizing == 2 || CH.grip_br_rect.isPointInside(raton);
		const SColor gColTR = hovTR ? SColor((irr::u32)(245 * ca), 246, 208, 96) : SColor((irr::u32)(120 * ca), 170, 184, 212);
		const SColor gColBR = hovBR ? SColor((irr::u32)(245 * ca), 246, 208, 96) : SColor((irr::u32)(105 * ca), 170, 184, 212);
		Linea(x1 - 12.f * s, y0 + 5.f * s, x1 - 5.f * s, y0 + 5.f * s, std::max(1.f, 1.2f * s), gColTR);
		Linea(x1 - 5.f * s, y0 + 5.f * s, x1 - 5.f * s, y0 + 12.f * s, std::max(1.f, 1.2f * s), gColTR);
		Linea(x1 - 10.f * s, y1 - 4.f * s, x1 - 4.f * s, y1 - 4.f * s, std::max(1.f, 1.2f * s), gColBR);
		Linea(x1 - 4.f * s, y1 - 10.f * s, x1 - 4.f * s, y1 - 4.f * s, std::max(1.f, 1.2f * s), gColBR);
	}

	// 4) Mensajes del chat (con auto-fade estilo LoL en reposo y texto completo en hover/typing)
	const float baseOffsetY = (totalH < CH.view_h) ? (CH.view_h - totalH) : 0.f;
	float ly = (float)CH.list_rect.UpperLeftCorner.Y + baseOffsetY - CH.scroll;
	const float listTop = (float)CH.list_rect.UpperLeftCorner.Y;
	const float listBot = (float)CH.list_rect.LowerRightCorner.Y;

	if(lines.empty() && ca > 0.05f) {
		Texto(fMsg, Tr(L"No messages yet. Press Enter to say hi!", L"Sin mensajes aún. ¡Pulsa Enter para escribir!"),
			  CH.list_rect, SColor((irr::u32)(140 * ca), 166, 178, 204), true, &CH.list_rect);
	} else {
		for(const auto& rl : lines) {
			const float yBot = ly + lh;
			if(yBot >= listTop && ly <= listBot) {
				const float age = std::max(0.f, nowSec - rl.arrivedAt);
				const float passiveA = (age <= CHAT_HOLD_SEC) ? 1.f : clamp01(1.f - (age - CHAT_HOLD_SEC) / CHAT_FADE_SEC);
				const float lineA = std::max(ca, passiveA);
				if(lineA > 0.015f) {
					// En modo pasivo (sin marco), fondo ultra-sutil por linea para legibilidad sobre cualquier tablero
					const float scrimA = (1.f - ca) * passiveA;
					if(scrimA > 0.02f) {
						const float pillW = std::min((float)CH.list_rect.getWidth(),
							(float)AnchoTexto(fMsg, rl.sender + rl.text) + 14.f * s);
						const float sx0 = (float)CH.list_rect.UpperLeftCorner.X - 4.f * s;
						const float sx1 = sx0 + pillW;
						const float sy0 = std::max(listTop, ly);
						const float sy1 = std::min(listBot, yBot);
						if(sy1 > sy0) {
							if(!PillSDF(sx0, sy0, sx1, sy1, SColor(115, 6, 9, 16), SColor(135, 4, 6, 12), SColor(0, 0, 0, 0), 5.f * s, 0.f, 0.f, scrimA))
								RectV(sx0, sy0, sx1, sy1, SColor((irr::u32)(125 * scrimA), 6, 9, 16), SColor((irr::u32)(135 * scrimA), 4, 6, 12));
						}
					}
					const irr::u32 alphaByte = (irr::u32)(255 * lineA);
					int tx = CH.list_rect.UpperLeftCorner.X + 2;
					if(rl.firstOfMsg && !rl.sender.empty()) {
						const int sw = AnchoTexto(fMsg, rl.sender);
						const irr::core::recti rs(tx, (int)ly, std::min(CH.list_rect.LowerRightCorner.X, tx + sw + 2), (int)yBot);
						Texto(fMsg, rl.sender, rs, ColorRemitente(rl.kind, alphaByte), false, &CH.list_rect);
						tx += sw;
					}
					if(!rl.text.empty()) {
						const SColor bodyCol = (rl.kind == ChatSenderKind::SYSTEM)
							? SColor(alphaByte, 178, 224, 248)
							: SColor(alphaByte, 238, 242, 250);
						const irr::core::recti rt(tx, (int)ly, CH.list_rect.LowerRightCorner.X, (int)yBot);
						Texto(fMsg, rl.text, rt, bodyCol, false, &CH.list_rect);
					}
				}
			}
			ly += lh;
		}
	}

	// 5) Scrollbar arrastrable + boton salto a lo ultimo (visibles cuando el marco esta activo)
	if(ca > 0.05f && CH.max_scroll > 0.5f) {
		const float sx = x1 - 7.f * s;
		const float padSB = std::max(5.f, 6.f * s);
		CH.scroll_track = irr::core::recti((int)(sx - padSB), (int)listTop, (int)(sx + padSB), (int)listBot);
		const bool sbHov = CH.dragging_scroll || CH.scroll_track.isPointInside(raton);
		const float halfW = sbHov ? std::max(2.3f, 2.3f * s) : std::max(1.4f, 1.4f * s);
		const float th = listBot - listTop;
		const float thumbH = std::max(20.f * s, th * (CH.view_h / std::max(1.f, totalH)));
		const float thumbY = listTop + (th - thumbH) * (CH.scroll / CH.max_scroll);
		RectV(sx - halfW, listTop, sx + halfW, listBot, SColor((irr::u32)((sbHov ? 90 : 55) * ca), 185, 195, 215), SColor((irr::u32)((sbHov ? 90 : 55) * ca), 185, 195, 215));
		RectV(sx - halfW, thumbY, sx + halfW, thumbY + thumbH,
			  sbHov ? SColor((irr::u32)(245 * ca), 248, 212, 104) : SColor((irr::u32)(215 * ca), 118, 214, 172),
			  sbHov ? SColor((irr::u32)(245 * ca), 214, 166, 56) : SColor((irr::u32)(215 * ca), 72, 174, 132));
	} else {
		CH.scroll_track = irr::core::recti();
		CH.dragging_scroll = false;
	}

	if(ca > 0.05f && !CH.stick_bottom && CH.max_scroll - CH.scroll > lh) {
		const float jw = 22.f * s, jh = 20.f * s;
		const float jx1 = (float)CH.list_rect.LowerRightCorner.X - 2.f * s;
		const float jy1 = listBot - 3.f * s;
		CH.jump_bot_rect = irr::core::recti((int)(jx1 - jw), (int)(jy1 - jh), (int)jx1, (int)jy1);
		const bool hovJ = CH.jump_bot_rect.isPointInside(raton);
		if(!PillSDF((float)CH.jump_bot_rect.UpperLeftCorner.X, (float)CH.jump_bot_rect.UpperLeftCorner.Y, jx1, jy1,
					hovJ ? SColor(235, 240, 196, 78) : SColor(200, 24, 32, 50),
					hovJ ? SColor(245, 192, 140, 38) : SColor(215, 14, 19, 32),
					SColor(220, 240, 196, 78), 7.f * s, std::max(1.f, s), 0.45f, ca))
			RectV((float)CH.jump_bot_rect.UpperLeftCorner.X, (float)CH.jump_bot_rect.UpperLeftCorner.Y, jx1, jy1, SColor(210, 24, 32, 50), SColor(220, 14, 19, 32));
		Texto(fMsg, L"↓", CH.jump_bot_rect, hovJ ? SColor((irr::u32)(255 * ca), 24, 18, 8) : SColor((irr::u32)(245 * ca), 246, 214, 112), true);
	} else {
		CH.jump_bot_rect = irr::core::recti();
	}

	// 6) Barra inferior de escritura Glassmorphism (visible en hover o escribiendo)
	if(ca > 0.03f) {
		const float ix0 = (float)CH.input_rect.UpperLeftCorner.X;
		const float iy0 = (float)CH.input_rect.UpperLeftCorner.Y;
		const float ix1 = (float)CH.input_rect.LowerRightCorner.X;
		const float iy1 = (float)CH.input_rect.LowerRightCorner.Y;
		const bool readOnly = ChatSoloLectura();
		const SColor inTop = CH.typing ? SColor(215, 22, 28, 46) : SColor(155, 16, 20, 34);
		const SColor inBot = CH.typing ? SColor(232, 14, 18, 32) : SColor(180, 10, 13, 24);
		const SColor inBdr = CH.typing ? SColor(240, 242, 198, 82) : SColor(110, 138, 164, 198);

		if(!PillSDF(ix0, iy0, ix1, iy1, inTop, inBot, inBdr, 8.f * s, std::max(1.f, (CH.typing ? 1.3f : 1.0f) * s), CH.typing ? 0.50f : 0.28f, ca)) {
			RectV(ix0, iy0, ix1, iy1, inTop, inBot);
			Contorno(ix0, iy0, ix1 - 1, iy1 - 1, 1, inBdr);
		}

		const irr::core::recti textClip((int)(ix0 + 9.f * s), (int)iy0, (int)(ix1 - 9.f * s), (int)iy1);
		if(readOnly) {
			Texto(fMsg, Tr(L"Read-only in Replay / Solo", L"Solo lectura en Repetición / Solo"),
				  textClip, SColor((irr::u32)(145 * ca), 160, 172, 196), false, &textClip);
		} else if(!CH.typing && CH.input.empty()) {
			Texto(fMsg, Tr(L"Press Enter to chat...", L"Pulsa Enter para chatear..."),
				  textClip, SColor((irr::u32)(155 * ca), 168, 184, 212), false, &textClip);
		} else {
			CH.caret = std::min(CH.caret, CH.input.size());
			const std::wstring prefix = CH.input.substr(0, CH.caret);
			const int caretPx = AnchoTexto(fMsg, prefix);
			const int availW = std::max(20, textClip.getWidth() - 4);
			const int scrollX = std::max(0, caretPx - availW + (int)(12.f * s));

			if(CH.select_all && !CH.input.empty()) {
				const int fullW = std::min(availW, AnchoTexto(fMsg, CH.input));
				RectV((float)textClip.UpperLeftCorner.X, iy0 + 4.f * s,
					  (float)(textClip.UpperLeftCorner.X + fullW), iy1 - 4.f * s,
					  SColor((irr::u32)(110 * ca), 240, 196, 78), SColor((irr::u32)(110 * ca), 210, 160, 52));
			}

			const irr::core::recti drawR(textClip.UpperLeftCorner.X - scrollX, textClip.UpperLeftCorner.Y,
										 textClip.LowerRightCorner.X + scrollX + 40, textClip.LowerRightCorner.Y);
			Texto(fMsg, CH.input, drawR, SColor((irr::u32)(255 * ca), 248, 250, 255), false, &textClip);

			// Cursor parpadeante dorado
			if(CH.typing && std::fmod(CH.caret_blink_t, 1.0f) < 0.56f) {
				const float cx = (float)(textClip.UpperLeftCorner.X + caretPx - scrollX);
				if(cx >= (float)textClip.UpperLeftCorner.X - 1.f && cx <= (float)textClip.LowerRightCorner.X + 1.f) {
					RectV(cx, iy0 + 5.f * s, cx + std::max(1.5f, 1.6f * s), iy1 - 5.f * s,
						  SColor(255, 252, 220, 118), SColor(255, 232, 184, 68));
				}
			}
		}
	}
	(void)bw;
}

bool EventoChatDuelo(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building)
		return false;

	// ---- 1) Eventos de teclado ----
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
		if(g->HasFocus(irr::gui::EGUIET_EDIT_BOX))
			return false;
		const auto k = ev.KeyInput.Key;

		// Si estamos escribiendo en nuestro chat LoL, capturar TODO el teclado para no disparar atajos del duelo
		if(CH.visible && CH.typing) {
			if(!ev.KeyInput.PressedDown)
				return true;
			CH.caret_blink_t = 0.f;

			if(k == irr::KEY_ESCAPE) {
				CH.typing = false;
				CH.select_all = false;
				return true;
			}
			if(k == irr::KEY_RETURN) {
				EnviarMensajeChatActual();
				return true;
			}
			if(ev.KeyInput.Control && k == irr::KEY_KEY_A) {
				CH.select_all = !CH.input.empty();
				CH.caret = CH.input.size();
				return true;
			}
			if(ev.KeyInput.Control && k == irr::KEY_KEY_V) {
				if(const wchar_t* clip = Utils::OSOperator ? Utils::OSOperator->getTextFromClipboard() : nullptr) {
					if(CH.select_all) {
						CH.input.clear();
						CH.caret = 0;
						CH.select_all = false;
					}
					for(; *clip && CH.input.size() < CHAT_MAX_LEN; ++clip) {
						if(*clip >= 0x20 && *clip != L'\r' && *clip != L'\n') {
							CH.input.insert(CH.input.begin() + (std::ptrdiff_t)CH.caret, *clip);
							++CH.caret;
						}
					}
				}
				return true;
			}
			if(k == irr::KEY_BACK) {
				if(CH.select_all) {
					CH.input.clear();
					CH.caret = 0;
					CH.select_all = false;
				} else if(CH.caret > 0 && !CH.input.empty()) {
					CH.input.erase(CH.caret - 1, 1);
					--CH.caret;
				}
				return true;
			}
			if(k == irr::KEY_DELETE) {
				if(CH.select_all) {
					CH.input.clear();
					CH.caret = 0;
					CH.select_all = false;
				} else if(CH.caret < CH.input.size()) {
					CH.input.erase(CH.caret, 1);
				}
				return true;
			}
			if(k == irr::KEY_LEFT) {
				CH.select_all = false;
				if(CH.caret > 0) --CH.caret;
				return true;
			}
			if(k == irr::KEY_RIGHT) {
				CH.select_all = false;
				if(CH.caret < CH.input.size()) ++CH.caret;
				return true;
			}
			if(k == irr::KEY_HOME) {
				CH.select_all = false;
				CH.caret = 0;
				return true;
			}
			if(k == irr::KEY_END) {
				CH.select_all = false;
				CH.caret = CH.input.size();
				return true;
			}
			const wchar_t ch = ev.KeyInput.Char;
			if(!ev.KeyInput.Control && ch >= 0x20 && ch != 0x7f) {
				if(CH.select_all) {
					CH.input.clear();
					CH.caret = 0;
					CH.select_all = false;
				}
				if(CH.input.size() < CHAT_MAX_LEN) {
					CH.input.insert(CH.input.begin() + (std::ptrdiff_t)CH.caret, ch);
					++CH.caret;
				}
				return true;
			}
			return true;
		}

		// Hotkey Enter para abrir y enfocar el chat cuando no hay ningun modal de duelo abierto
		if(ev.KeyInput.PressedDown && k == irr::KEY_RETURN && !HayModalSobrePanelDuelo() && !ChatSoloLectura()) {
			CH.visible = true;
			CH.typing = true;
			CH.caret = CH.input.size();
			CH.select_all = false;
			CH.caret_blink_t = 0.f;
			CH.stick_bottom = true;
			return true;
		}
		return false;
	}

	// ---- 2) Eventos de raton ----
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT || !CH.visible)
		return false;
	if(HayModalSobrePanelDuelo() && !CH.dragging && CH.resizing == 0 && !CH.dragging_scroll && !CH.typing)
		return false;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);

	// Arrastre activo de posicion
	if(CH.dragging) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			CH.dragging = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			const int bw = CH.box_rect.getWidth(), bh = CH.box_rect.getHeight();
			const int nx = std::max((int)(6.f * s), std::min((int)(W - 6.f * s) - bw, p.X - CH.drag_off.X));
			const int ny = std::max((int)(54.f * s), std::min((int)(H - 6.f * s) - bh, p.Y - CH.drag_off.Y));
			GuardarRectEnNormalizado(irr::core::recti(nx, ny, nx + bw, ny + bh), W, H);
			return true;
		}
		return true;
	}

	// Redimensionamiento activo (esquina sup-der o inf-der)
	if(CH.resizing != 0) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			CH.resizing = 0;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			const int dx = p.X - CH.resize_start_mouse.X;
			const int dy = p.Y - CH.resize_start_mouse.Y;
			const int minW = (int)(166.f * s), maxW = (int)std::min(W * 0.62f, 560.f * s);
			const int minH = (int)(90.f * s), maxH = (int)std::min(H * 0.68f, 430.f * s);
			irr::core::recti r = CH.resize_start_rect;
			const int newW = std::max(minW, std::min(maxW, CH.resize_start_rect.getWidth() + dx));
			r.LowerRightCorner.X = std::min((int)(W - 6.f * s), r.UpperLeftCorner.X + newW);
			if(CH.resizing == 1) {
				// Esquina superior derecha: expande hacia arriba y derecha
				const int bot = CH.resize_start_rect.LowerRightCorner.Y;
				const int newH = std::max(minH, std::min(maxH, CH.resize_start_rect.getHeight() - dy));
				r.UpperLeftCorner.Y = std::max((int)(54.f * s), bot - newH);
				r.LowerRightCorner.Y = bot;
			} else {
				// Esquina inferior derecha: expande hacia abajo y derecha
				const int top = CH.resize_start_rect.UpperLeftCorner.Y;
				const int newH = std::max(minH, std::min(maxH, CH.resize_start_rect.getHeight() + dy));
				r.UpperLeftCorner.Y = top;
				r.LowerRightCorner.Y = std::min((int)(H - 6.f * s), top + newH);
			}
			GuardarRectEnNormalizado(r, W, H);
			return true;
		}
		return true;
	}

	// Arrastre de scrollbar
	auto AplicarDragChatSB = [&](int my) {
		if(CH.max_scroll <= 0.f) return;
		const float sy0 = (float)CH.scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)CH.scroll_track.getHeight());
		const float total = CH.view_h + CH.max_scroll;
		const float thumbH = std::max(20.f, th * (CH.view_h / std::max(1.f, total)));
		const float usable = std::max(1.f, th - thumbH);
		const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - thumbH * 0.5f) / usable));
		CH.scroll = CH.scroll_obj = frac * CH.max_scroll;
		CH.stick_bottom = (CH.max_scroll - CH.scroll) < 4.f;
	};
	if(CH.dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			CH.dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			AplicarDragChatSB(p.Y);
			return true;
		}
		return true;
	}

	const bool inside = CH.box_rect.isPointInside(p);
	const bool insideGhost = CH.chrome_a < 0.05f && CH.ghost_pill_rect.isPointInside(p);

	if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL && inside && CH.chrome_a > 0.05f) {
		if(CH.max_scroll > 0.f) {
			const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
			CH.scroll_obj = std::max(0.f, std::min(CH.scroll_obj - d * 36.f * s, CH.max_scroll));
			CH.stick_bottom = (CH.max_scroll - CH.scroll_obj) < 4.f;
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		if(!inside && !insideGhost) {
			if(CH.typing)
				CH.typing = false; // clic fuera cierra el foco de escritura y deja pasar el clic al tablero
			return false;
		}
		if(insideGhost) {
			if(!ChatSoloLectura()) {
				CH.typing = true;
				CH.caret = CH.input.size();
				CH.caret_blink_t = 0.f;
			}
			return true;
		}
		if(CH.grip_tr_rect.isPointInside(p)) {
			CH.resizing = 1;
			CH.resize_start_mouse = p;
			CH.resize_start_rect = CH.box_rect;
			return true;
		}
		if(CH.grip_br_rect.isPointInside(p)) {
			CH.resizing = 2;
			CH.resize_start_mouse = p;
			CH.resize_start_rect = CH.box_rect;
			return true;
		}
		if(CH.hide_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			AlternarChatVisible();
			return true;
		}
		if(CH.clear_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			BorrarHistorialChat();
			return true;
		}
		if(CH.jump_bot_rect.getWidth() > 0 && CH.jump_bot_rect.isPointInside(p)) {
			CH.stick_bottom = true;
			CH.scroll_obj = CH.max_scroll;
			return true;
		}
		if(CH.max_scroll > 0.f && CH.scroll_track.isPointInside(p)) {
			CH.dragging_scroll = true;
			AplicarDragChatSB(p.Y);
			return true;
		}
		if(CH.input_rect.isPointInside(p)) {
			if(!ChatSoloLectura()) {
				CH.typing = true;
				CH.caret = CH.input.size();
				CH.select_all = false;
				CH.caret_blink_t = 0.f;
			}
			return true;
		}
		if(CH.header_rect.isPointInside(p)) {
			const float now = TiempoSegundos();
			if(now - CH.last_header_click_t < 0.32f) {
				RestaurarGeometriaChatDefecto();
				CH.last_header_click_t = -10.f;
				return true;
			}
			CH.last_header_click_t = now;
			CH.dragging = true;
			CH.drag_off = p - CH.box_rect.UpperLeftCorner;
			return true;
		}
		// Clic dentro del cuerpo del chat: absorbe sin propagar al tablero
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP && (inside || insideGhost))
		return true;

	return false;
}

bool SobreChatDuelo(int x, int y) {
	if(!mainGame || !mainGame->dInfo.isInDuel || mainGame->is_building)
		return false;
	const irr::core::vector2di p(x, y);
	return CH.visible && CH.chrome_a > 0.15f && CH.box_rect.isPointInside(p);
}

} // namespace fino
} // namespace ygo

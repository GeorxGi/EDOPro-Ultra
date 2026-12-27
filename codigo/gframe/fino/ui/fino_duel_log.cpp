#include "../fino_internal.h"
#include "duelclient.h"
#include "utils.h"

namespace ygo {
namespace fino {

// ============================================================================
// Etapa 5.2 — Duel Log estilo Master Duel (drawer Glassmorphism a la derecha)
// ============================================================================
namespace {

enum class LogFiltro : int {
	ALL = 0,
	CARDS = 1,
	CHAINS = 2,
	COMBAT = 3
};

struct LogEntry {
	LogTipo tipo = LogTipo::INFO;
	int turn = 0;
	int player = -1;       // 0 = jugador local (abajo), 1 = rival (arriba), -1 = sistema
	uint32_t code = 0;     // carta principal (0 si oculta o no aplica)
	uint32_t p1 = 0;       // subtipo / objetivo / eslabon / prevLoc / fase
	uint32_t p2 = 0;       // zona / directo / disabled / curLoc
	uint32_t p3 = 0;       // reason
	int delta = 0;         // cambio de LP o cantidad robada
	int value = 0;         // nuevo LP o modo de LP
	std::wstring rawText;  // texto nativo de AddLog (para INFO)
};

struct LogCardHit {
	irr::core::recti rect;
	uint32_t code = 0;
};

struct DuelLogUI {
	bool open = false;
	float open_a = 0.f;       // animacion suave 0..1 de entrada/salida
	LogFiltro filtro = LogFiltro::ALL;

	// Feed estructurado protegido por mutex (escrito desde hilo de duelo, leido en render)
	std::mutex mtx;
	std::vector<LogEntry> entries;
	int current_turn = 0;
	int current_turn_player = 0;

	// Scroll suave con auto-stick al ultimo evento
	float scroll = 0.f;
	float scroll_obj = 0.f;
	float max_scroll = 0.f;
	float view_h = 200.f;
	bool stick_bottom = true;
	bool dragging_scroll = false;
	size_t last_seen_count = 0;

	// Hover / preview / doble clic de cartas
	uint32_t hovered_code = 0;
	uint32_t last_preview_code = 0;
	uint32_t selected_code = 0;
	std::vector<LogCardHit> card_hits;

	// Geometria del ultimo frame para hit-testing
	irr::core::recti box_rect;
	irr::core::recti list_rect;
	irr::core::recti clear_rect;
	irr::core::recti close_rect;
	irr::core::recti filter_rects[4];
	irr::core::recti scroll_track;
	irr::core::recti jump_bot_rect;
} DL;

constexpr size_t LOG_MAX_ENTRIES = 1800;

bool CoincideFiltroLog(const LogEntry& e, LogFiltro f) {
	switch(f) {
	case LogFiltro::ALL:
		return true;
	case LogFiltro::CARDS:
		return e.tipo == LogTipo::INVOCAR || e.tipo == LogTipo::COLOCAR ||
			   e.tipo == LogTipo::ACTIVAR || e.tipo == LogTipo::NEGAR ||
			   e.tipo == LogTipo::MOVER || (e.tipo == LogTipo::INFO && e.code != 0);
	case LogFiltro::CHAINS:
		return e.tipo == LogTipo::ACTIVAR || e.tipo == LogTipo::NEGAR ||
			   (e.tipo == LogTipo::INFO && e.code != 0);
	case LogFiltro::COMBAT:
		return e.tipo == LogTipo::ATAQUE || e.tipo == LogTipo::VIDA;
	}
	return true;
}

std::wstring TruncarTextoLog(irr::gui::CGUITTFont* f, const std::wstring& s, int maxW) {
	if(!f || maxW <= 8 || AnchoTexto(f, s) <= maxW)
		return s;
	std::wstring out = s;
	while(out.size() > 1 && AnchoTexto(f, out + L"…") > maxW)
		out.pop_back();
	return out + L"…";
}

std::wstring NombreJugadorLog(int player) {
	auto g = mainGame;
	const bool espectador = g && (g->dInfo.isReplay || g->dInfo.player_type >= 7);
	if(player == 0) {
		if(espectador && !g->dInfo.selfnames.empty() && !g->dInfo.selfnames[0].empty())
			return g->dInfo.selfnames[0];
		return Tr(L"YOU", L"TÚ");
	}
	if(player == 1) {
		if(espectador && !g->dInfo.opponames.empty() && !g->dInfo.opponames[0].empty())
			return g->dInfo.opponames[0];
		return Tr(L"OPPONENT", L"RIVAL");
	}
	return Tr(L"DUEL", L"DUELO");
}

SColor ColorJugadorLog(int player, irr::u32 alpha = 255) {
	if(player == 0)
		return SColor(alpha, 244, 200, 82);  // oro
	if(player == 1)
		return SColor(alpha, 240, 96, 104);  // carmesi
	return SColor(alpha, 102, 204, 248);     // cian sistema
}

std::wstring NombreZonaLog(uint32_t loc) {
	if(loc & LOCATION_OVERLAY) return Tr(L"Xyz Material", L"Material Xyz");
	if(loc & LOCATION_HAND)    return Tr(L"Hand", L"Mano");
	if(loc & LOCATION_MZONE)   return Tr(L"Field", L"Campo");
	if(loc & LOCATION_FZONE)   return Tr(L"Field Zone", L"Zona Campo");
	if(loc & LOCATION_PZONE)   return Tr(L"Pendulum", L"Péndulo");
	if(loc & LOCATION_SZONE)   return Tr(L"Spell/Trap", L"M/T");
	if(loc & LOCATION_GRAVE)   return Tr(L"GY", L"Cementerio");
	if(loc & LOCATION_REMOVED) return Tr(L"Banished", L"Destierro");
	if(loc & LOCATION_EXTRA)   return Tr(L"Extra Deck", L"Deck Extra");
	if(loc & LOCATION_DECK)    return Tr(L"Deck", L"Mazo");
	return L"";
}

struct FaseLogInfo {
	const wchar_t* tag;
	const wchar_t* nombre;
	SColor color;
};

FaseLogInfo InfoFaseLog(uint16_t fase) {
	if(fase & PHASE_DRAW)    return { L"DP", Tr(L"Draw Phase", L"Fase de Robo"), SColor(255, 84, 204, 248) };
	if(fase & PHASE_STANDBY) return { L"SP", Tr(L"Standby Phase", L"Fase de Espera"), SColor(255, 146, 170, 248) };
	if(fase & PHASE_MAIN1)   return { L"M1", Tr(L"Main Phase 1", L"Fase Principal 1"), SColor(255, 242, 196, 72) };
	if(fase & (PHASE_BATTLE_START | PHASE_BATTLE_STEP | PHASE_DAMAGE | PHASE_DAMAGE_CAL | PHASE_BATTLE))
		return { L"BP", Tr(L"Battle Phase", L"Fase de Batalla"), SColor(255, 242, 88, 86) };
	if(fase & PHASE_MAIN2)   return { L"M2", Tr(L"Main Phase 2", L"Fase Principal 2"), SColor(255, 244, 162, 66) };
	if(fase & PHASE_END)     return { L"EP", Tr(L"End Phase", L"Fase Final"), SColor(255, 186, 148, 248) };
	return { L"PH", Tr(L"Phase", L"Fase"), SColor(255, 168, 182, 210) };
}

std::wstring NombreCartaLog(uint32_t code, const wchar_t* fallback) {
	if(!code)
		return fallback;
	auto n = gDataManager->GetName(code);
	if(n.empty())
		return fallback;
	return std::wstring(n.data(), n.size());
}

struct AccionVisualLog {
	std::wstring badge;
	SColor badgeCol;
	std::wstring titulo;
	std::wstring detalle;
	uint32_t code2 = 0;
	bool tieneDefensorOculto = false;
};

AccionVisualLog DescribirAccionCarta(const LogEntry& e) {
	AccionVisualLog v{};
	switch(e.tipo) {
	case LogTipo::INVOCAR: {
		v.titulo = NombreCartaLog(e.code, Tr(L"Monster", L"Monstruo"));
		if(e.p1 == 0) {
			v.badge = Tr(L"NORMAL", L"NORMAL");
			v.badgeCol = SColor(255, 242, 196, 74);
			v.detalle = Tr(L"Normal Summon", L"Invocación Normal");
		} else if(e.p1 == 1) {
			v.badge = Tr(L"SPECIAL", L"ESPECIAL");
			v.badgeCol = SColor(255, 92, 196, 250);
			v.detalle = Tr(L"Special Summon", L"Invocación Especial");
		} else {
			v.badge = Tr(L"FLIP", L"VOLTEO");
			v.badgeCol = SColor(255, 246, 174, 68);
			v.detalle = Tr(L"Flip Summon", L"Invocación por Volteo");
		}
		break;
	}
	case LogTipo::COLOCAR: {
		const bool esMon = (e.p1 & LOCATION_MZONE) != 0;
		v.badge = Tr(L"SET", L"COLOCAR");
		v.badgeCol = SColor(255, 142, 162, 216);
		v.titulo = NombreCartaLog(e.code, esMon ? Tr(L"Face-down Monster", L"Monstruo boca abajo") : Tr(L"Face-down Spell/Trap", L"Mágica/Trampa boca abajo"));
		v.detalle = esMon ? Tr(L"Set in Defense", L"Colocado en Defensa") : Tr(L"Set in Spell/Trap Zone", L"Colocada en Zona M/T");
		break;
	}
	case LogTipo::ACTIVAR: {
		const uint32_t cl = e.p1 > 0 ? e.p1 : 1u;
		v.badge = L"CL" + std::to_wstring(cl);
		v.badgeCol = cl >= 2 ? SColor(255, 250, 148, 64) : SColor(255, 246, 204, 78);
		v.titulo = NombreCartaLog(e.code, Tr(L"Card Effect", L"Efecto de carta"));
		const std::wstring zona = NombreZonaLog(e.p2);
		v.detalle = zona.empty()
			? Tr(L"Effect Activated", L"Efecto activado")
			: (std::wstring(Tr(L"Activated · ", L"Activada · ")) + zona);
		break;
	}
	case LogTipo::NEGAR: {
		v.badge = e.p2 ? Tr(L"DISABLED", L"ANULADO") : Tr(L"NEGATED", L"NEGADO");
		v.badgeCol = SColor(255, 242, 82, 92);
		v.titulo = NombreCartaLog(e.code, Tr(L"Chain Effect", L"Efecto en cadena"));
		v.detalle = std::wstring(Tr(L"Chain Link ", L"Eslabón ")) + std::to_wstring(e.p1 > 0 ? e.p1 : 1u);
		break;
	}
	case LogTipo::ATAQUE: {
		const bool directo = e.p2 != 0;
		v.badge = directo ? Tr(L"DIRECT", L"DIRECTO") : Tr(L"ATTACK", L"ATAQUE");
		v.badgeCol = SColor(255, 244, 86, 90);
		v.titulo = NombreCartaLog(e.code, Tr(L"Monster", L"Monstruo"));
		if(directo) {
			v.detalle = Tr(L"Direct Attack!", L"¡Ataque directo!");
		} else {
			v.code2 = e.p1;
			v.tieneDefensorOculto = (e.p1 == 0);
			v.detalle = std::wstring(L"⚔ ") + NombreCartaLog(e.p1, Tr(L"Face-down Monster", L"Monstruo boca abajo"));
		}
		break;
	}
	case LogTipo::MOVER: {
		const uint32_t prevLoc = e.p1;
		const uint32_t curLoc = e.p2;
		const uint32_t reason = e.p3;
		const std::wstring origen = NombreZonaLog(prevLoc);
		v.titulo = NombreCartaLog(e.code, Tr(L"Face-down Card", L"Carta boca abajo"));
		if(prevLoc == 0 && (curLoc & LOCATION_MZONE)) {
			v.badge = Tr(L"TOKEN", L"FICHA");
			v.badgeCol = SColor(255, 82, 212, 178);
			v.detalle = Tr(L"Token summoned", L"Ficha invocada");
		} else if((prevLoc & LOCATION_ONFIELD) && (curLoc & LOCATION_ONFIELD)) {
			v.badge = Tr(L"CONTROL", L"CONTROL");
			v.badgeCol = SColor(255, 142, 158, 248);
			v.detalle = Tr(L"Switched control", L"Cambió de control");
		} else if(curLoc & LOCATION_REMOVED) {
			v.badge = Tr(L"BANISHED", L"DESTIERRO");
			v.badgeCol = SColor(255, 184, 128, 250);
			v.detalle = origen.empty() ? Tr(L"Banished", L"Desterrada") : (origen + L" → " + Tr(L"Banished", L"Destierro"));
		} else if(curLoc & LOCATION_GRAVE) {
			if(reason & REASON_DESTROY) {
				v.badge = Tr(L"DESTROYED", L"DESTRUIDA");
				v.badgeCol = SColor(255, 240, 102, 86);
			} else if(reason & REASON_DISCARD) {
				v.badge = Tr(L"DISCARDED", L"DESCARTADA");
				v.badgeCol = SColor(255, 118, 184, 234);
			} else if(reason & REASON_RELEASE) {
				v.badge = Tr(L"TRIBUTED", L"SACRIFICIO");
				v.badgeCol = SColor(255, 238, 174, 72);
			} else if(prevLoc & LOCATION_OVERLAY) {
				v.badge = Tr(L"DETACHED", L"MATERIAL");
				v.badgeCol = SColor(255, 204, 146, 242);
			} else if(reason & (REASON_FUSION | REASON_SYNCHRO | REASON_LINK | REASON_RITUAL)) {
				v.badge = Tr(L"MATERIAL", L"MATERIAL");
				v.badgeCol = SColor(255, 92, 198, 238);
			} else {
				v.badge = Tr(L"TO GY", L"AL GY");
				v.badgeCol = SColor(255, 106, 174, 238);
			}
			v.detalle = origen.empty() ? Tr(L"Sent to GY", L"Al Cementerio") : (origen + L" → " + Tr(L"GY", L"Cementerio"));
		} else if(curLoc & LOCATION_HAND) {
			v.badge = Tr(L"TO HAND", L"A LA MANO");
			v.badgeCol = SColor(255, 86, 212, 158);
			v.detalle = origen.empty() ? Tr(L"Added to Hand", L"Añadida a la Mano") : (origen + L" → " + Tr(L"Hand", L"Mano"));
		} else if(curLoc & LOCATION_EXTRA) {
			v.badge = Tr(L"TO EXTRA", L"AL EXTRA");
			v.badgeCol = SColor(255, 134, 176, 238);
			v.detalle = origen.empty() ? Tr(L"To Extra Deck", L"Al Deck Extra") : (origen + L" → " + Tr(L"Extra Deck", L"Deck Extra"));
		} else {
			v.badge = Tr(L"TO DECK", L"AL MAZO");
			v.badgeCol = SColor(255, 128, 176, 232);
			v.detalle = origen.empty() ? Tr(L"Returned to Deck", L"Devuelta al Mazo") : (origen + L" → " + Tr(L"Deck", L"Mazo"));
		}
		break;
	}
	default: {
		// INFO nativa con codigo de carta (objetivo, revelada, efecto perdido)
		v.titulo = NombreCartaLog(e.code, Tr(L"Card", L"Carta"));
		const bool esRevelada = e.rawText.rfind(L"*[", 0) == 0;
		v.badge = esRevelada ? Tr(L"REVEAL", L"REVELADA") : Tr(L"EVENT", L"EVENTO");
		v.badgeCol = esRevelada ? SColor(255, 104, 210, 248) : SColor(255, 176, 192, 224);
		v.detalle = esRevelada ? std::wstring(Tr(L"Card revealed", L"Carta revelada")) : e.rawText;
		break;
	}
	}
	return v;
}

bool EsTarjetaCartaLog(const LogEntry& e) {
	return e.tipo == LogTipo::INVOCAR || e.tipo == LogTipo::COLOCAR ||
		   e.tipo == LogTipo::ACTIVAR || e.tipo == LogTipo::NEGAR ||
		   e.tipo == LogTipo::ATAQUE || e.tipo == LogTipo::MOVER ||
		   (e.tipo == LogTipo::INFO && e.code != 0);
}

void DibujarMiniCartaLog(uint32_t code, int player, float x0, float y0, float w, float h,
						 const irr::core::recti& clip, float a, bool resaltada) {
	auto g = mainGame;
	const float clipTop = (float)clip.UpperLeftCorner.Y;
	const float clipBot = (float)clip.LowerRightCorner.Y;
	const float vy0 = std::max(y0, clipTop);
	const float vy1 = std::min(y0 + h, clipBot);
	if(vy1 <= vy0 + 0.5f)
		return;

	irr::video::ITexture* tex = nullptr;
	SColor frameCol(220, 126, 144, 176);
	if(code != 0) {
		tex = g->imageManager.GetTextureCard(code, imgType::ART);
		if(const auto* cd = gDataManager->GetCardData(code))
			frameCol = ColorMarco(cd->type);
	}
	if(!tex) {
		tex = g->imageManager.tCover[player == 1 ? 1 : 0];
		if(!tex) tex = g->imageManager.tUnknown;
	}

	// Sombra y borde del marco
	const float pad = resaltada ? 1.8f : 1.1f;
	const float by0 = std::max(y0 - pad, clipTop);
	const float by1 = std::min(y0 + h + pad, clipBot);
	if(by1 > by0) {
		const SColor bCol = resaltada
			? SColor((irr::u32)(245 * a), 252, 222, 118)
			: SColor((irr::u32)(205 * a), frameCol.getRed(), frameCol.getGreen(), frameCol.getBlue());
		RectV(x0 - pad, by0, x0 + w + pad, by1, bCol, Oscuro(bCol, 0.72f));
	}

	if(tex) {
		const float v0 = (vy0 - y0) / std::max(1.f, h);
		const float v1 = (vy1 - y0) / std::max(1.f, h);
		const vector2df q[4] = { { x0, vy0 }, { x0 + w, vy0 }, { x0, vy1 }, { x0 + w, vy1 } };
		const SColor c((irr::u32)(255 * a), 255, 255, 255);
		const SColor cols[4] = { c, c, c, c };
		Quad4(tex, q, cols, false, irr::core::rectf(0.f, v0, 1.f, v1));
	}
}

void BorrarHistorialLog() {
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		DL.entries.clear();
		DL.current_turn = 0;
		DL.current_turn_player = 0;
	}
	if(mainGame && mainGame->lstLog) {
		mainGame->lstLog->clear();
		mainGame->logParam.clear();
	}
	DL.scroll = DL.scroll_obj = DL.max_scroll = 0.f;
	DL.stick_bottom = true;
	DL.last_seen_count = 0;
	DL.hovered_code = 0;
	DL.selected_code = 0;
}

} // namespace

// ---- Feed publico llamado desde duelclient.cpp y game.cpp (thread-safe) ----
void LogLimpiar() {
	std::lock_guard<std::mutex> lk(DL.mtx);
	DL.entries.clear();
	DL.current_turn = 0;
	DL.current_turn_player = 0;
}

void LogTurno(int turno, int jugador) {
	LogEntry e;
	e.tipo = LogTipo::TURNO;
	e.turn = turno;
	e.player = jugador;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		DL.current_turn = turno;
		DL.current_turn_player = jugador;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

void LogFase(uint16_t fase) {
	LogEntry e;
	e.tipo = LogTipo::FASE;
	e.p1 = fase;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		e.turn = DL.current_turn;
		e.player = DL.current_turn_player;
		// Evitar fases duplicadas consecutivas (p. ej. sub-pasos de Battle)
		if(!DL.entries.empty() && DL.entries.back().tipo == LogTipo::FASE && DL.entries.back().p1 == fase)
			return;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

void LogCarta(LogTipo tipo, int jugador, uint32_t code, uint32_t p1, uint32_t p2, uint32_t p3) {
	LogEntry e;
	e.tipo = tipo;
	e.player = jugador;
	e.code = code;
	e.p1 = p1;
	e.p2 = p2;
	e.p3 = p3;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		e.turn = DL.current_turn;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

void LogVida(int jugador, int delta, int nuevoLP, int modo) {
	LogEntry e;
	e.tipo = LogTipo::VIDA;
	e.player = jugador;
	e.delta = delta;
	e.value = nuevoLP;
	e.p3 = (uint32_t)modo;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		e.turn = DL.current_turn;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

void LogRobo(int jugador, int cantidad) {
	if(cantidad <= 0)
		return;
	LogEntry e;
	e.tipo = LogTipo::ROBO;
	e.player = jugador;
	e.delta = cantidad;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		e.turn = DL.current_turn;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

void LogNativo(const wchar_t* texto, int param) {
	if(!texto || !*texto)
		return;
	LogEntry e;
	e.tipo = LogTipo::INFO;
	e.player = -1;
	e.code = param > 0 ? (uint32_t)param : 0u;
	e.rawText = texto;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		e.turn = DL.current_turn;
		if(DL.entries.size() >= LOG_MAX_ENTRIES)
			DL.entries.erase(DL.entries.begin(), DL.entries.begin() + 256);
		DL.entries.push_back(std::move(e));
	}
}

// ---- Control y render del drawer de Duel Log ----
bool LogAbierto() {
	return DL.open;
}

void AlternarLogAbierto() {
	DL.open = !DL.open;
	if(DL.open) {
		DL.stick_bottom = true;
		DL.dragging_scroll = false;
	} else {
		DL.dragging_scroll = false;
		DL.hovered_code = 0;
	}
}

void CerrarLogDuelo() {
	DL.open = false;
	DL.dragging_scroll = false;
	DL.hovered_code = 0;
}

void ReiniciarLogDuelo() {
	DL.open = false;
	DL.open_a = 0.f;
	DL.filtro = LogFiltro::ALL;
	DL.scroll = DL.scroll_obj = DL.max_scroll = 0.f;
	DL.stick_bottom = true;
	DL.dragging_scroll = false;
	DL.last_seen_count = 0;
	DL.hovered_code = 0;
	DL.last_preview_code = 0;
	DL.selected_code = 0;
	DL.card_hits.clear();
	LogLimpiar();
}

bool SobrePanelesDuelo(int x, int y);

void DibujarLogDuelo(float dt) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building) {
		DL.open_a = 0.f;
		return;
	}

	DL.open_a = clamp01(DL.open_a + (DL.open ? dt / 165.f : -dt / 145.f));
	if(DL.open_a < 0.01f) {
		DL.card_hits.clear();
		DL.hovered_code = 0;
		return;
	}

	FuentesHUD();
	FuentesPanel();
	auto* fBody = fMini ? fMini : fTexto;
	auto* fTitle = fPan ? fPan : fBody;
	if(!fBody)
		return;

	// Instantanea thread-safe de las entradas actuales
	std::vector<LogEntry> snap;
	{
		std::lock_guard<std::mutex> lk(DL.mtx);
		snap = DL.entries;
	}
	if(snap.size() != DL.last_seen_count) {
		DL.last_seen_count = snap.size();
		if(DL.stick_bottom)
			DL.scroll_obj = 1e9f;
	}

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const float a = easeOutCubic(DL.open_a);
	const auto raton = g->device->getCursorControl()->getPosition();
	const bool modalAbierto = HayModalSobrePanelDuelo();

	const float dockLeft = DockIzquierda() > 10.f ? DockIzquierda() : (W - 40.f * s);
	const float dw = std::min(W * 0.34f, 326.f * s);
	const float slideOff = (1.f - a) * 28.f * s;
	const float x1 = dockLeft - 8.f * s + slideOff;
	const float x0 = x1 - dw;
	const float y0 = 56.f * s;
	const float y1 = H - 14.f * s;

	DL.box_rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);

	// 1) Contenedor principal Glassmorphism
	if(!PanelVidrio(x0, y0, x1, y1,
					SColor(186, 12, 16, 28), SColor(220, 7, 10, 19),
					SColor((irr::u32)(185 * a), 88, 198, 244), 12.f, a, 0.94f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(232 * a), 12, 16, 28), SColor((irr::u32)(242 * a), 7, 10, 19));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(185 * a), 88, 198, 244));
	}

	// 2) Cabecera (icono + titulo + contador + botones Limpiar / Cerrar)
	const float hdrH = 34.f * s;
	const float hy1 = y0 + hdrH;
	RectH(x0 + 12.f * s, hy1, x1 - 12.f * s, hy1 + 1.f,
		  SColor((irr::u32)(110 * a), 88, 198, 244), SColor((irr::u32)(22 * a), 88, 198, 244));
	IconoAtlas(33, x0 + 19.f * s, y0 + hdrH * 0.5f, 16.f * s, SColor((irr::u32)(245 * a), 96, 206, 248));

	DL.close_rect = irr::core::recti((int)(x1 - 30.f * s), (int)(y0 + 7.f * s), (int)(x1 - 10.f * s), (int)(hy1 - 7.f * s));
	DL.clear_rect = irr::core::recti((int)(x1 - 86.f * s), (int)(y0 + 7.f * s), (int)(x1 - 35.f * s), (int)(hy1 - 7.f * s));

	const std::wstring titleStr = Tr(L"Duel Log", L"Registro de Duelo");
	const int titleW = AnchoTexto(fTitle, titleStr);
	Texto(fTitle, titleStr,
		  irr::core::recti((int)(x0 + 32.f * s), (int)y0, (int)(DL.clear_rect.UpperLeftCorner.X - 30.f * s), (int)hy1),
		  SColor((irr::u32)(248 * a), 238, 244, 255), false, &DL.box_rect);

	// Chip de conteo junto al titulo
	const float cntX0 = x0 + 36.f * s + (float)titleW;
	const std::wstring cntStr = std::to_wstring(snap.size());
	const float cntW = std::max(22.f * s, (float)AnchoTexto(fBody, cntStr) + 12.f * s);
	if(cntX0 + cntW < (float)DL.clear_rect.UpperLeftCorner.X - 4.f * s) {
		const float cy0 = y0 + 9.f * s, cy1 = hy1 - 9.f * s;
		if(!PillSDF(cntX0, cy0, cntX0 + cntW, cy1, SColor(150, 28, 48, 72), SColor(170, 18, 32, 50), SColor(135, 92, 198, 244), 7.f * s, std::max(1.f, s), 0.35f, a))
			RectV(cntX0, cy0, cntX0 + cntW, cy1, SColor((irr::u32)(150 * a), 28, 48, 72), SColor((irr::u32)(170 * a), 18, 32, 50));
		Texto(fBody, cntStr, irr::core::recti((int)cntX0, (int)cy0, (int)(cntX0 + cntW), (int)cy1), SColor((irr::u32)(240 * a), 146, 224, 252), true);
	}

	// Boton Limpiar
	const bool hovClr = !modalAbierto && DL.clear_rect.isPointInside(raton);
	if(!PillSDF((float)DL.clear_rect.UpperLeftCorner.X, (float)DL.clear_rect.UpperLeftCorner.Y,
				(float)DL.clear_rect.LowerRightCorner.X, (float)DL.clear_rect.LowerRightCorner.Y,
				hovClr ? SColor(195, 52, 62, 86) : SColor(115, 24, 30, 46),
				hovClr ? SColor(210, 34, 42, 60) : SColor(135, 16, 20, 32),
				hovClr ? SColor(210, 198, 212, 238) : SColor(85, 134, 154, 188), 6.f * s, std::max(1.f, s), 0.30f, a))
		RectV((float)DL.clear_rect.UpperLeftCorner.X, (float)DL.clear_rect.UpperLeftCorner.Y,
			  (float)DL.clear_rect.LowerRightCorner.X, (float)DL.clear_rect.LowerRightCorner.Y, SColor((irr::u32)(140 * a), 24, 30, 46), SColor((irr::u32)(160 * a), 16, 20, 32));
	Texto(fBody, Tr(L"Clear", L"Limpiar"), DL.clear_rect, SColor((irr::u32)((hovClr ? 255 : 200) * a), 220, 228, 244), true);

	// Boton Cerrar (X)
	const bool hovCls = !modalAbierto && DL.close_rect.isPointInside(raton);
	if(!PillSDF((float)DL.close_rect.UpperLeftCorner.X, (float)DL.close_rect.UpperLeftCorner.Y,
				(float)DL.close_rect.LowerRightCorner.X, (float)DL.close_rect.LowerRightCorner.Y,
				hovCls ? SColor(205, 198, 62, 76) : SColor(115, 24, 30, 46),
				hovCls ? SColor(220, 144, 38, 48) : SColor(135, 16, 20, 32),
				hovCls ? SColor(240, 250, 132, 142) : SColor(85, 134, 154, 188), 6.f * s, std::max(1.f, s), 0.30f, a))
		RectV((float)DL.close_rect.UpperLeftCorner.X, (float)DL.close_rect.UpperLeftCorner.Y,
			  (float)DL.close_rect.LowerRightCorner.X, (float)DL.close_rect.LowerRightCorner.Y, SColor((irr::u32)(140 * a), 24, 30, 46), SColor((irr::u32)(160 * a), 16, 20, 32));
	Texto(fBody, L"×", DL.close_rect, SColor((irr::u32)((hovCls ? 255 : 215) * a), 238, 242, 252), true);

	// 3) Barra de filtros (4 micro-pills SDF)
	const float filtY0 = hy1 + 7.f * s;
	const float filtH = 22.f * s;
	const float padX = 10.f * s;
	const float gapF = 5.f * s;
	const float fw = (dw - padX * 2.f - gapF * 3.f) * 0.25f;
	const wchar_t* filtLabels[4] = {
		Tr(L"All", L"Todo"),
		Tr(L"Cards", L"Cartas"),
		Tr(L"Chains", L"Cadenas"),
		Tr(L"Combat", L"Batalla")
	};
	const SColor filtAcc[4] = {
		SColor(255, 92, 202, 248),
		SColor(255, 242, 196, 76),
		SColor(255, 250, 152, 68),
		SColor(255, 242, 88, 92)
	};
	for(int i = 0; i < 4; ++i) {
		const float fx0 = x0 + padX + i * (fw + gapF);
		const float fx1 = fx0 + fw;
		DL.filter_rects[i] = irr::core::recti((int)fx0, (int)filtY0, (int)fx1, (int)(filtY0 + filtH));
		const bool act = (int)DL.filtro == i;
		const bool hov = !modalAbierto && DL.filter_rects[i].isPointInside(raton);
		const SColor ac = filtAcc[i];
		const SColor topC = act ? SColor(220, (irr::u32)(28 + ac.getRed() * 0.34f), (irr::u32)(32 + ac.getGreen() * 0.34f), (irr::u32)(44 + ac.getBlue() * 0.34f))
			: (hov ? SColor(165, 36, 44, 64) : SColor(115, 20, 26, 40));
		const SColor botC = act ? SColor(235, (irr::u32)(16 + ac.getRed() * 0.20f), (irr::u32)(18 + ac.getGreen() * 0.20f), (irr::u32)(26 + ac.getBlue() * 0.20f))
			: (hov ? SColor(180, 22, 28, 44) : SColor(135, 13, 17, 28));
		const SColor bdrC = act ? SColor(235, ac.getRed(), ac.getGreen(), ac.getBlue())
			: (hov ? SColor(165, ac.getRed(), ac.getGreen(), ac.getBlue()) : SColor(75, 128, 146, 178));
		if(!PillSDF(fx0, filtY0, fx1, filtY0 + filtH, topC, botC, bdrC, 7.f * s, std::max(1.f, s), act ? 0.55f : 0.25f, a))
			RectV(fx0, filtY0, fx1, filtY0 + filtH, topC, botC);
		Texto(fBody, filtLabels[i], DL.filter_rects[i],
			  act ? SColor((irr::u32)(255 * a), 252, 250, 240) : SColor((irr::u32)((hov ? 245 : 185) * a), 206, 216, 236), true);
	}

	// 4) Area de lista y filtrado (conservando encabezados de turno si tienen eventos visibles)
	const float sbW = 11.f * s;
	const float footerH = 18.f * s;
	DL.list_rect = irr::core::recti(
		(int)(x0 + padX),
		(int)(filtY0 + filtH + 8.f * s),
		(int)(x1 - padX - sbW),
		(int)(y1 - footerH - 4.f * s));
	const float listTop = (float)DL.list_rect.UpperLeftCorner.Y;
	const float listBot = (float)DL.list_rect.LowerRightCorner.Y;
	const float listW = (float)DL.list_rect.getWidth();

	// Construir indices filtrados: incluir TURNO solo si su bloque tiene al menos 1 item visible (o en filtro ALL)
	std::vector<size_t> visibleIdx;
	visibleIdx.reserve(snap.size());
	for(size_t i = 0; i < snap.size(); ++i) {
		if(snap[i].tipo == LogTipo::TURNO) {
			if(DL.filtro == LogFiltro::ALL) {
				visibleIdx.push_back(i);
			} else {
				bool tieneHijos = false;
				for(size_t j = i + 1; j < snap.size() && snap[j].tipo != LogTipo::TURNO; ++j) {
					if(CoincideFiltroLog(snap[j], DL.filtro)) {
						tieneHijos = true;
						break;
					}
				}
				if(tieneHijos)
					visibleIdx.push_back(i);
			}
		} else if(CoincideFiltroLog(snap[i], DL.filtro)) {
			visibleIdx.push_back(i);
		}
	}

	// Calcular altura de cada fila visible
	const float rowGap = 5.f * s;
	const float cardThumbW = 30.f * s;
	const float cardThumbH = cardThumbW * CARD_IMG_HEIGHT_F / CARD_IMG_WIDTH_F;
	const float cardRowH = std::max(50.f * s, cardThumbH + 10.f * s);
	const float turnRowH = 26.f * s;
	const float phaseRowH = 21.f * s;
	const float lpRowH = 30.f * s;
	const float lineH = std::max(15.f * s, (float)fBody->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.15f);

	struct LayoutItem {
		size_t idx;
		float h;
		std::vector<std::wstring> wrapped; // usado para INFO sin carta / ROBO
	};
	std::vector<LayoutItem> layout;
	layout.reserve(visibleIdx.size());
	float totalH = 0.f;
	for(size_t vi : visibleIdx) {
		const auto& e = snap[vi];
		LayoutItem li{};
		li.idx = vi;
		if(e.tipo == LogTipo::TURNO) {
			li.h = turnRowH;
		} else if(e.tipo == LogTipo::FASE) {
			li.h = phaseRowH;
		} else if(e.tipo == LogTipo::VIDA) {
			li.h = lpRowH;
		} else if(EsTarjetaCartaLog(e)) {
			li.h = cardRowH;
		} else if(e.tipo == LogTipo::ROBO) {
			li.h = 25.f * s;
		} else {
			li.wrapped = Envolver(fBody, e.rawText, std::max(60, (int)(listW - 22.f * s)));
			if(li.wrapped.empty()) li.wrapped.push_back(e.rawText);
			li.h = std::max(24.f * s, (float)li.wrapped.size() * lineH + 10.f * s);
		}
		totalH += li.h + rowGap;
		layout.push_back(std::move(li));
	}
	if(!layout.empty())
		totalH -= rowGap;

	DL.view_h = std::max(40.f, listBot - listTop);
	DL.max_scroll = std::max(0.f, totalH - DL.view_h);
	if(DL.stick_bottom)
		DL.scroll_obj = DL.max_scroll;
	DL.scroll_obj = std::max(0.f, std::min(DL.scroll_obj, DL.max_scroll));
	if(DL.dragging_scroll)
		DL.scroll = DL.scroll_obj;
	else
		DL.scroll += (DL.scroll_obj - DL.scroll) * std::min(1.f, dt / 60.f);

	// 5) Render de filas visibles + recoleccion de hitboxes de cartas para hover/clic/doble clic
	DL.card_hits.clear();
	uint32_t newHoverCode = 0;
	const bool mouseInList = !modalAbierto && DL.list_rect.isPointInside(raton);

	if(layout.empty()) {
		const std::wstring vacio = snap.empty()
			? Tr(L"Duel events will appear here\nas the match unfolds.", L"Los eventos del duelo aparecerán\naquí conforme avance la partida.")
			: Tr(L"No events match this filter yet.", L"Aún no hay eventos en este filtro.");
		const auto linesEmpty = Envolver(fBody, vacio, std::max(80, (int)(listW - 16.f * s)));
		float ey = listTop + DL.view_h * 0.42f - (float)linesEmpty.size() * lineH * 0.5f;
		for(const auto& l : linesEmpty) {
			Texto(fBody, l, irr::core::recti(DL.list_rect.UpperLeftCorner.X, (int)ey, DL.list_rect.LowerRightCorner.X, (int)(ey + lineH)),
				  SColor((irr::u32)(155 * a), 168, 182, 208), true, &DL.list_rect);
			ey += lineH;
		}
	} else {
		float ry = listTop - DL.scroll;
		const float rx0 = (float)DL.list_rect.UpperLeftCorner.X;
		const float rx1 = (float)DL.list_rect.LowerRightCorner.X;

		for(const auto& li : layout) {
			const float ry1 = ry + li.h;
			if(ry1 >= listTop && ry <= listBot) {
				const auto& e = snap[li.idx];
				const float cy0 = std::max(ry, listTop);
				const float cy1 = std::min(ry1, listBot);
				const irr::core::recti rowFull((int)rx0, (int)ry, (int)rx1, (int)ry1);
				const irr::core::recti rowVis((int)rx0, (int)cy0, (int)rx1, (int)cy1);

				if(e.tipo == LogTipo::TURNO) {
					// Separador dorado / carmesi de turno estilo Master Duel
					const SColor tc = ColorJugadorLog(e.player, 255);
					const std::wstring lbl = std::wstring(Tr(L"TURN ", L"TURNO ")) + std::to_wstring(e.turn) + L"  ·  " + NombreJugadorLog(e.player);
					const std::wstring lblFit = TruncarTextoLog(fBody, lbl, (int)(listW - 44.f * s));
					const float bw = std::min(listW - 12.f * s, (float)AnchoTexto(fBody, lblFit) + 22.f * s);
					const float bx0 = (rx0 + rx1 - bw) * 0.5f;
					const float bx1 = bx0 + bw;
					const float midY = (ry + ry1) * 0.5f;
					if(midY >= listTop && midY <= listBot) {
						RectH(rx0 + 2.f * s, midY - 0.5f * s, bx0 - 6.f * s, midY + 0.5f * s,
							  SColor((irr::u32)(18 * a), tc.getRed(), tc.getGreen(), tc.getBlue()),
							  SColor((irr::u32)(165 * a), tc.getRed(), tc.getGreen(), tc.getBlue()));
						RectH(bx1 + 6.f * s, midY - 0.5f * s, rx1 - 2.f * s, midY + 0.5f * s,
							  SColor((irr::u32)(165 * a), tc.getRed(), tc.getGreen(), tc.getBlue()),
							  SColor((irr::u32)(18 * a), tc.getRed(), tc.getGreen(), tc.getBlue()));
					}
					const float py0 = std::max(ry + 3.f * s, listTop);
					const float py1 = std::min(ry1 - 3.f * s, listBot);
					if(py1 > py0) {
						const SColor pTop(195, (irr::u32)(22 + tc.getRed() * 0.22f), (irr::u32)(22 + tc.getGreen() * 0.22f), (irr::u32)(28 + tc.getBlue() * 0.22f));
						const SColor pBot(215, (irr::u32)(12 + tc.getRed() * 0.14f), (irr::u32)(12 + tc.getGreen() * 0.14f), (irr::u32)(18 + tc.getBlue() * 0.14f));
						if(!PillSDF(bx0, py0, bx1, py1, pTop, pBot, SColor(225, tc.getRed(), tc.getGreen(), tc.getBlue()), 9.f * s, std::max(1.f, s), 0.50f, a))
							RectV(bx0, py0, bx1, py1, pTop, pBot);
					}
					Texto(fBody, lblFit, rowFull, SColor((irr::u32)(252 * a), 255, 246, 220), true, &DL.list_rect);

				} else if(e.tipo == LogTipo::FASE) {
					// Pildora compacta de fase con color semantico
					const auto fi = InfoFaseLog((uint16_t)e.p1);
					const std::wstring pTxt = std::wstring(fi.tag) + L"  ·  " + fi.nombre;
					const float pw = std::min(listW - 24.f * s, (float)AnchoTexto(fBody, pTxt) + 28.f * s);
					const float px0 = (rx0 + rx1 - pw) * 0.5f;
					const float px1 = px0 + pw;
					const float py0 = std::max(ry + 1.5f * s, listTop);
					const float py1 = std::min(ry1 - 1.5f * s, listBot);
					if(py1 > py0) {
						if(!PillSDF(px0, py0, px1, py1,
									SColor(135, 22, 27, 42), SColor(155, 14, 18, 30),
									SColor(130, fi.color.getRed(), fi.color.getGreen(), fi.color.getBlue()), 9.f * s, std::max(1.f, s), 0.25f, a))
							RectV(px0, py0, px1, py1, SColor((irr::u32)(135 * a), 22, 27, 42), SColor((irr::u32)(155 * a), 14, 18, 30));
						const float dotY = (ry + ry1) * 0.5f;
						if(dotY >= listTop + 2.f && dotY <= listBot - 2.f)
							Icono(tDisco, px0 + 10.f * s, dotY, 6.f * s, SColor((irr::u32)(245 * a), fi.color.getRed(), fi.color.getGreen(), fi.color.getBlue()));
					}
					Texto(fBody, pTxt, irr::core::recti((int)(px0 + 16.f * s), (int)ry, (int)(px1 - 6.f * s), (int)ry1),
						  SColor((irr::u32)(230 * a), 220, 228, 244), false, &DL.list_rect);

				} else if(e.tipo == LogTipo::VIDA) {
					// Tarjeta de cambio de LP
					const SColor pCol = ColorJugadorLog(e.player, 255);
					const bool esPago = (e.p3 == 2);
					const bool esSet = (e.p3 == 3);
					const bool positivo = e.delta > 0;
					const SColor deltaCol = esPago ? SColor(255, 102, 188, 250)
						: (esSet ? SColor(255, 244, 198, 86) : (positivo ? SColor(255, 84, 224, 152) : SColor(255, 248, 92, 98)));
					if(cy1 > cy0) {
						if(!PillSDF(rx0, cy0, rx1, cy1,
									SColor(150, 20, 25, 38), SColor(175, 13, 17, 28),
									SColor(115, deltaCol.getRed(), deltaCol.getGreen(), deltaCol.getBlue()), 8.f * s, std::max(1.f, s), 0.30f, a))
							RectV(rx0, cy0, rx1, cy1, SColor((irr::u32)(150 * a), 20, 25, 38), SColor((irr::u32)(175 * a), 13, 17, 28));
						// Franja lateral de jugador
						const float sy0 = std::max(ry + 4.f * s, listTop);
						const float sy1 = std::min(ry1 - 4.f * s, listBot);
						if(sy1 > sy0)
							RectV(rx0 + 3.f * s, sy0, rx0 + 6.f * s, sy1, SColor((irr::u32)(235 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()), SColor((irr::u32)(180 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()));
					}
					std::wstring deltaStr;
					if(esSet)
						deltaStr = std::wstring(L"LP → ") + std::to_wstring(e.value);
					else {
						deltaStr = (e.delta > 0 ? L"+" : L"") + std::to_wstring(e.delta) + L" LP";
						if(esPago)
							deltaStr += Tr(L" (Cost)", L" (Costo)");
					}
					const std::wstring jugStr = NombreJugadorLog(e.player);
					const std::wstring remStr = std::wstring(L"→ ") + std::to_wstring(e.value) + L" LP";
					const int remW = AnchoTexto(fBody, remStr) + (int)(8.f * s);
					const int jugW = std::min((int)(72.f * s), AnchoTexto(fBody, jugStr) + (int)(8.f * s));
					Texto(fBody, TruncarTextoLog(fBody, jugStr, jugW),
						  irr::core::recti((int)(rx0 + 11.f * s), (int)ry, (int)(rx0 + 11.f * s + jugW), (int)ry1),
						  SColor((irr::u32)(225 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()), false, &DL.list_rect);
					Texto(fBody, deltaStr,
						  irr::core::recti((int)(rx0 + 13.f * s + jugW), (int)ry, (int)(rx1 - remW - 6.f * s), (int)ry1),
						  SColor((irr::u32)(252 * a), deltaCol.getRed(), deltaCol.getGreen(), deltaCol.getBlue()), false, &DL.list_rect);
					if(!esSet) {
						Texto(fBody, remStr,
							  irr::core::recti((int)(rx1 - remW - 4.f * s), (int)ry, (int)(rx1 - 6.f * s), (int)ry1),
							  SColor((irr::u32)(205 * a), 214, 224, 242), false, &DL.list_rect);
					}

				} else if(EsTarjetaCartaLog(e)) {
					// Tarjeta interactiva con miniatura de carta (hover previsualiza, clic fija, doble clic inspeccion 3D)
					const auto av = DescribirAccionCarta(e);
					const SColor pCol = ColorJugadorLog(e.player, 255);
					const bool tieneDef = (e.tipo == LogTipo::ATAQUE) && (av.code2 != 0 || av.tieneDefensorOculto);
					const float defX0 = rx1 - cardThumbW - 7.f * s;
					const irr::core::recti defVis((int)defX0, (int)cy0, (int)(rx1 - 4.f * s), (int)cy1);

					const bool rowHov = mouseInList && rowVis.isPointInside(raton);
					const bool defHov = rowHov && tieneDef && av.code2 != 0 && defVis.isPointInside(raton);
					const uint32_t activeCode = defHov ? av.code2 : e.code;
					if(rowHov && activeCode != 0)
						newHoverCode = activeCode;

					// Registrar hitboxes clicables (defensor primero para prioridad en su miniatura)
					if(tieneDef && av.code2 != 0 && defVis.getHeight() > 0)
						DL.card_hits.push_back({ defVis, av.code2 });
					if(e.code != 0 && rowVis.getHeight() > 0)
						DL.card_hits.push_back({ rowVis, e.code });

					const bool esSel = (e.code != 0 && e.code == DL.selected_code) || (av.code2 != 0 && av.code2 == DL.selected_code);
					if(cy1 > cy0) {
						const SColor bgTop = rowHov ? SColor(195, 34, 42, 62) : (esSel ? SColor(180, 30, 38, 56) : SColor(148, 19, 24, 38));
						const SColor bgBot = rowHov ? SColor(215, 22, 28, 44) : (esSel ? SColor(200, 19, 24, 38) : SColor(172, 12, 16, 27));
						const SColor bdr = rowHov
							? SColor(225, av.badgeCol.getRed(), av.badgeCol.getGreen(), av.badgeCol.getBlue())
							: (esSel ? SColor(195, 242, 200, 82) : SColor(78, 118, 136, 170));
						if(!PillSDF(rx0, cy0, rx1, cy1, bgTop, bgBot, bdr, 8.f * s, std::max(1.f, s), rowHov ? 0.52f : 0.25f, a))
							RectV(rx0, cy0, rx1, cy1, bgTop, bgBot);
						// Barra lateral de jugador (oro / carmesi / cian)
						const float sy0 = std::max(ry + 5.f * s, listTop);
						const float sy1 = std::min(ry1 - 5.f * s, listBot);
						if(sy1 > sy0)
							RectV(rx0 + 3.f * s, sy0, rx0 + 6.f * s, sy1,
								  SColor((irr::u32)(240 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()),
								  SColor((irr::u32)(185 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()));
					}

					// Miniatura principal izquierda
					const float tx0 = rx0 + 10.f * s;
					const float ty0 = ry + (li.h - cardThumbH) * 0.5f;
					DibujarMiniCartaLog(e.code, e.player, tx0, ty0, cardThumbW, cardThumbH, DL.list_rect, a, rowHov && !defHov && e.code != 0);

					// Miniatura secundaria derecha en ataques contra monstruos
					if(tieneDef)
						DibujarMiniCartaLog(av.code2, e.player == 0 ? 1 : 0, defX0, ty0, cardThumbW, cardThumbH, DL.list_rect, a, defHov);

					// Area de texto central
					const float textX0 = tx0 + cardThumbW + 8.f * s;
					const float textX1 = tieneDef ? (defX0 - 7.f * s) : (rx1 - 8.f * s);
					const int availW = std::max(40, (int)(textX1 - textX0));

					// Fila superior: Nombre de la carta
					const float nameY0 = ry + 4.f * s;
					const float nameY1 = ry + li.h * 0.52f;
					const std::wstring fitTitle = TruncarTextoLog(fTitle, av.titulo, availW);
					Texto(fTitle, fitTitle,
						  irr::core::recti((int)textX0, (int)nameY0, (int)textX1, (int)nameY1),
						  rowHov ? SColor((irr::u32)(255 * a), 255, 246, 212) : SColor((irr::u32)(245 * a), 238, 242, 252),
						  false, &DL.list_rect);

					// Fila inferior: Micro-chip semantico + detalle
					const float subY0 = ry + li.h * 0.53f;
					const float subY1 = ry1 - 5.f * s;
					const float badgeW = std::min((float)availW * 0.56f, (float)AnchoTexto(fBody, av.badge) + 12.f * s);
					const float by0 = std::max(subY0 + 1.f * s, listTop);
					const float by1 = std::min(subY1 - 1.f * s, listBot);
					if(by1 > by0) {
						const SColor bTop(215, (irr::u32)(28 + av.badgeCol.getRed() * 0.32f), (irr::u32)(28 + av.badgeCol.getGreen() * 0.32f), (irr::u32)(34 + av.badgeCol.getBlue() * 0.32f));
						const SColor bBot(230, (irr::u32)(16 + av.badgeCol.getRed() * 0.20f), (irr::u32)(16 + av.badgeCol.getGreen() * 0.20f), (irr::u32)(22 + av.badgeCol.getBlue() * 0.20f));
						if(!PillSDF(textX0, by0, textX0 + badgeW, by1, bTop, bBot,
									SColor(220, av.badgeCol.getRed(), av.badgeCol.getGreen(), av.badgeCol.getBlue()), 5.f * s, std::max(1.f, s), 0.35f, a))
							RectV(textX0, by0, textX0 + badgeW, by1, bTop, bBot);
					}
					Texto(fBody, TruncarTextoLog(fBody, av.badge, (int)(badgeW - 4.f * s)),
						  irr::core::recti((int)textX0, (int)subY0, (int)(textX0 + badgeW), (int)subY1),
						  SColor((irr::u32)(252 * a), std::min(255u, av.badgeCol.getRed() + 35u), std::min(255u, av.badgeCol.getGreen() + 35u), std::min(255u, av.badgeCol.getBlue() + 35u)),
						  true, &DL.list_rect);

					const float detX0 = textX0 + badgeW + 6.f * s;
					if(detX0 + 16.f * s < textX1 && !av.detalle.empty()) {
						const std::wstring fitDet = TruncarTextoLog(fBody, av.detalle, (int)(textX1 - detX0));
						Texto(fBody, fitDet,
							  irr::core::recti((int)detX0, (int)subY0, (int)textX1, (int)subY1),
							  SColor((irr::u32)(210 * a), 192, 206, 228), false, &DL.list_rect);
					}

				} else if(e.tipo == LogTipo::ROBO) {
					// Robo de cartas compacto
					const SColor pCol = ColorJugadorLog(e.player, 255);
					if(cy1 > cy0) {
						if(!PillSDF(rx0, cy0, rx1, cy1, SColor(125, 18, 24, 38), SColor(145, 12, 16, 28), SColor(75, 92, 164, 212), 7.f * s, std::max(1.f, s), 0.20f, a))
							RectV(rx0, cy0, rx1, cy1, SColor((irr::u32)(125 * a), 18, 24, 38), SColor((irr::u32)(145 * a), 12, 16, 28));
						const float sy0 = std::max(ry + 4.f * s, listTop);
						const float sy1 = std::min(ry1 - 4.f * s, listBot);
						if(sy1 > sy0)
							RectV(rx0 + 3.f * s, sy0, rx0 + 6.f * s, sy1, SColor((irr::u32)(220 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()), SColor((irr::u32)(170 * a), pCol.getRed(), pCol.getGreen(), pCol.getBlue()));
					}
					const std::wstring drawTxt = NombreJugadorLog(e.player) + L"  ·  " +
						(e.delta == 1 ? Tr(L"Drew 1 card", L"Robó 1 carta")
									  : (std::wstring(Tr(L"Drew ", L"Robó ")) + std::to_wstring(e.delta) + Tr(L" cards", L" cartas")));
					Texto(fBody, TruncarTextoLog(fBody, drawTxt, (int)(listW - 18.f * s)),
						  irr::core::recti((int)(rx0 + 11.f * s), (int)ry, (int)(rx1 - 6.f * s), (int)ry1),
						  SColor((irr::u32)(225 * a), 188, 224, 248), false, &DL.list_rect);

				} else {
					// Entrada nativa de sistema / moneda / dado / zona (multilinea sin cortes)
					if(cy1 > cy0) {
						if(!PillSDF(rx0, cy0, rx1, cy1, SColor(125, 18, 23, 36), SColor(145, 12, 15, 26), SColor(80, 110, 168, 210), 7.f * s, std::max(1.f, s), 0.20f, a))
							RectV(rx0, cy0, rx1, cy1, SColor((irr::u32)(125 * a), 18, 23, 36), SColor((irr::u32)(145 * a), 12, 15, 26));
					}
					float ly = ry + 5.f * s;
					for(const auto& l : li.wrapped) {
						Texto(fBody, l, irr::core::recti((int)(rx0 + 10.f * s), (int)ly, (int)(rx1 - 8.f * s), (int)(ly + lineH)),
							  SColor((irr::u32)(225 * a), 196, 220, 244), false, &DL.list_rect);
						ly += lineH;
					}
				}
			}
			ry += li.h + rowGap;
		}
	}

	// Previsualizacion instantanea de carta en el panel izquierdo al pasar el cursor
	DL.hovered_code = newHoverCode;
	if(newHoverCode != 0 && newHoverCode != DL.last_preview_code) {
		DL.last_preview_code = newHoverCode;
		g->ShowCardInfo(newHoverCode);
	}

	// 6) Scrollbar arrastrable
	if(DL.max_scroll > 0.5f) {
		const float sx = x1 - 7.f * s;
		const float padSB = std::max(5.f, 6.f * s);
		DL.scroll_track = irr::core::recti((int)(sx - padSB), (int)listTop, (int)(sx + padSB), (int)listBot);
		const bool sbHov = !modalAbierto && (DL.dragging_scroll || DL.scroll_track.isPointInside(raton));
		const float halfW = sbHov ? std::max(2.4f, 2.4f * s) : std::max(1.5f, 1.5f * s);
		const float th = listBot - listTop;
		const float thumbH = std::max(24.f * s, th * (DL.view_h / std::max(1.f, totalH)));
		const float thumbY = listTop + (th - thumbH) * (DL.scroll / DL.max_scroll);
		RectV(sx - halfW, listTop, sx + halfW, listBot,
			  SColor((irr::u32)((sbHov ? 92 : 55) * a), 185, 198, 220), SColor((irr::u32)((sbHov ? 92 : 55) * a), 185, 198, 220));
		RectV(sx - halfW, thumbY, sx + halfW, thumbY + thumbH,
			  sbHov ? SColor((irr::u32)(248 * a), 248, 212, 104) : SColor((irr::u32)(220 * a), 96, 206, 248),
			  sbHov ? SColor((irr::u32)(248 * a), 214, 166, 56) : SColor((irr::u32)(220 * a), 56, 152, 206));
	} else {
		DL.scroll_track = irr::core::recti();
		DL.dragging_scroll = false;
	}

	// 7) Boton flotante "↓ Reciente" cuando el jugador esta leyendo turnos anteriores
	if(!DL.stick_bottom && DL.max_scroll - DL.scroll > 26.f * s) {
		const std::wstring jTxt = Tr(L"↓ Latest", L"↓ Reciente");
		const float jw = std::max(68.f * s, (float)AnchoTexto(fBody, jTxt) + 18.f * s);
		const float jh = 22.f * s;
		const float jx1 = (float)DL.list_rect.LowerRightCorner.X - 4.f * s;
		const float jy1 = listBot - 6.f * s;
		DL.jump_bot_rect = irr::core::recti((int)(jx1 - jw), (int)(jy1 - jh), (int)jx1, (int)jy1);
		const bool hovJ = !modalAbierto && DL.jump_bot_rect.isPointInside(raton);
		if(!PillSDF((float)DL.jump_bot_rect.UpperLeftCorner.X, (float)DL.jump_bot_rect.UpperLeftCorner.Y, jx1, jy1,
					hovJ ? SColor(242, 244, 200, 82) : SColor(218, 22, 32, 52),
					hovJ ? SColor(248, 198, 146, 42) : SColor(232, 12, 18, 32),
					SColor(235, 244, 200, 82), 10.f * s, std::max(1.f, s), 0.50f, a))
			RectV((float)DL.jump_bot_rect.UpperLeftCorner.X, (float)DL.jump_bot_rect.UpperLeftCorner.Y, jx1, jy1, SColor(220, 22, 32, 52), SColor(230, 12, 18, 32));
		Texto(fBody, jTxt, DL.jump_bot_rect,
			  hovJ ? SColor((irr::u32)(255 * a), 24, 18, 8) : SColor((irr::u32)(250 * a), 248, 218, 118), true);
	} else {
		DL.jump_bot_rect = irr::core::recti();
	}

	// 8) Pie sutil de ayuda interactiva
	Texto(fBody, Tr(L"Hover to preview · Double-click for 3D view", L"Pasa el ratón para ver · Doble clic para vista 3D"),
		  irr::core::recti((int)(x0 + padX), (int)(y1 - footerH), (int)(x1 - padX), (int)(y1 - 2.f * s)),
		  SColor((irr::u32)(135 * a), 166, 180, 208), true, &DL.box_rect);
}

bool EventoLogDuelo(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building || !DL.open || DL.open_a < 0.05f)
		return false;
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	if(HayModalSobrePanelDuelo() && !DL.dragging_scroll)
		return false;

	const auto sz = g->driver->getScreenSize();
	const float s = (float)sz.Height / 640.f;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);

	auto AplicarDragLogSB = [&](int my) {
		if(DL.max_scroll <= 0.f) return;
		const float sy0 = (float)DL.scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)DL.scroll_track.getHeight());
		const float total = DL.view_h + DL.max_scroll;
		const float thumbH = std::max(24.f * s, th * (DL.view_h / std::max(1.f, total)));
		const float usable = std::max(1.f, th - thumbH);
		const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - thumbH * 0.5f) / usable));
		DL.scroll = DL.scroll_obj = frac * DL.max_scroll;
		DL.stick_bottom = (DL.max_scroll - DL.scroll) < 6.f;
	};

	if(DL.dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			DL.dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			AplicarDragLogSB(p.Y);
			return true;
		}
		return true;
	}

	const bool inside = DL.box_rect.isPointInside(p);
	if(!inside)
		return false;

	// Evitar que el tablero detras del drawer capture hover/cartas
	g->dField.hovered_card = nullptr;

	if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
		if(DL.max_scroll > 0.f) {
			const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
			DL.scroll_obj = std::max(0.f, std::min(DL.scroll_obj - d * 48.f * s, DL.max_scroll));
			DL.stick_bottom = (DL.max_scroll - DL.scroll_obj) < 6.f;
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_RMOUSE_LEFT_UP) {
		CerrarLogDuelo();
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_DOUBLE_CLICK) {
		if(DL.list_rect.isPointInside(p)) {
			for(const auto& hit : DL.card_hits) {
				if(hit.code != 0 && hit.rect.isPointInside(p)) {
					AbrirInspeccion(hit.code);
					return true;
				}
			}
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		if(DL.close_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			CerrarLogDuelo();
			return true;
		}
		if(DL.clear_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			BorrarHistorialLog();
			return true;
		}
		for(int i = 0; i < 4; ++i) {
			if(DL.filter_rects[i].isPointInside(p)) {
				SonidoMomento("boton_raton");
				DL.filtro = (LogFiltro)i;
				DL.stick_bottom = true;
				DL.scroll_obj = 1e9f;
				return true;
			}
		}
		if(DL.jump_bot_rect.getWidth() > 0 && DL.jump_bot_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			DL.stick_bottom = true;
			DL.scroll_obj = DL.max_scroll;
			return true;
		}
		if(DL.max_scroll > 0.f && DL.scroll_track.isPointInside(p)) {
			DL.dragging_scroll = true;
			AplicarDragLogSB(p.Y);
			return true;
		}
		if(DL.list_rect.isPointInside(p)) {
			for(const auto& hit : DL.card_hits) {
				if(hit.code != 0 && hit.rect.isPointInside(p)) {
					SonidoMomento("boton_raton");
					DL.selected_code = hit.code;
					DL.last_preview_code = hit.code;
					g->ShowCardInfo(hit.code);
					return true;
				}
			}
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP)
		return true;

	return false;
}

bool SobreLogDuelo(int x, int y) {
	if(!mainGame || !mainGame->dInfo.isInDuel || mainGame->is_building)
		return false;
	const irr::core::vector2di p(x, y);
	return DL.open && DL.open_a > 0.05f && DL.box_rect.isPointInside(p);
}

} // namespace fino
} // namespace ygo

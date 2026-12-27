#include "../fino_internal.h"
#include "utils.h"

namespace ygo {
namespace fino {

// fino_menus.cpp: menu de acciones de carta (activar, invocar, colocar...) y dialogos de reaccion Si/No
// con lenguaje Glassmorphism GPU, colores semanticos, iconos HD y tooltips contextuales bilingues (EN/ES)
// pensados para guiar tambien a jugadores nuevos.
namespace {
struct BotonMenu {
	irr::gui::IGUIButton* bt;
	int celda;
	bool principal;        // realce dorado principal (ej. Si)
	SColor acento;         // color semantico de la accion
	std::wstring etiqueta; // etiqueta corta clara bajo el icono
	std::wstring titulo;   // titulo completo en el tooltip de aprendizaje
	std::wstring badge;    // micro-chip rapido (1/turno, Sin limite, Batalla...)
	std::wstring ayuda;    // explicacion contextual adaptada a la carta tocada
	float cx, cy, d;
	irr::core::recti hitbox;
};
std::vector<BotonMenu> menu_botones;
irr::core::recti menu_rect;      // donde EDOPro puso el menu de la carta
irr::core::recti menu_bandeja;   // capsula Glassmorphism que envuelve la fila de acciones
bool menu_activo = false, pregunta_activa = false;
float menu_t = 0, pregunta_t = 0, menu_hover[12] = {};
int menu_apretado = -1;
irr::core::recti pregunta_caja;
// carta a la que se va a responder (se muestra al lado de la pregunta para poder leerla)
uint32_t pregunta_code = 0;
irr::core::recti pregunta_carta;
irr::core::recti pregunta_scroll_track;
RichCardTextCache pregunta_rich;
float pregunta_scroll = 0, pregunta_scroll_obj = 0, pregunta_max_scroll = 0;
float pregunta_line_h = 16.f, pregunta_view_h = 100.f;
bool pregunta_dragging_scroll = false;

bool EsconderGuardando(irr::gui::IGUIElement* el, irr::core::recti& guardado) {
	if(!el || !el->isVisible())
		return false;
	const auto r = el->getRelativePosition();
	if(r.UpperLeftCorner.X > -5000) {
		guardado = el->getAbsolutePosition();
		el->setRelativePosition(r + irr::core::vector2di(-20000, 0));
		return true;
	}
	return false;
}

float EaseOutBack(float k) {
	const float c1 = 1.70158f, c3 = c1 + 1;
	return 1 + c3 * std::pow(k - 1, 3.f) + c1 * std::pow(k - 1, 2.f);
}

SColor MezclaColorMenu(SColor a, SColor b, float k) {
	k = clamp01(k);
	return SColor(
		(irr::u32)(a.getAlpha() + (b.getAlpha() - a.getAlpha()) * k),
		(irr::u32)(a.getRed() + (b.getRed() - a.getRed()) * k),
		(irr::u32)(a.getGreen() + (b.getGreen() - a.getGreen()) * k),
		(irr::u32)(a.getBlue() + (b.getBlue() - a.getBlue()) * k));
}

void BotonAccionMenu(const BotonMenu& b, float escala_k, float hover, bool apretado, float alfa, float s) {
	const float d = b.d * escala_k * (1.f + 0.08f * hover) * (apretado ? 0.92f : 1.f);
	const float cx = b.cx, cy = b.cy;
	if(d < 2.f || alfa <= 0.01f)
		return;
	const float half = d * 0.5f;
	const float energy = b.principal ? std::max(0.75f, hover) : hover;

	// Halo luminoso semantico al pasar el cursor o en boton principal
	if(energy > 0.02f)
		Brillo({ cx, cy }, d * 2.15f, escala(b.acento, (b.principal ? 0.30f : 0.f) + 0.38f * hover * alfa));

	// Cuerpo SDF squircle moderno con color semantico
	const SColor baseTop(185,
		(irr::u32)(22 + b.acento.getRed() * 0.16f),
		(irr::u32)(25 + b.acento.getGreen() * 0.16f),
		(irr::u32)(38 + b.acento.getBlue() * 0.16f));
	const SColor baseBot(212,
		(irr::u32)(12 + b.acento.getRed() * 0.09f),
		(irr::u32)(14 + b.acento.getGreen() * 0.09f),
		(irr::u32)(24 + b.acento.getBlue() * 0.09f));
	const SColor actTop = b.principal
		? SColor(238, 240, 194, 72)
		: SColor(224,
			(irr::u32)(34 + b.acento.getRed() * 0.48f),
			(irr::u32)(36 + b.acento.getGreen() * 0.48f),
			(irr::u32)(46 + b.acento.getBlue() * 0.48f));
	const SColor actBot = b.principal
		? SColor(242, 186, 134, 34)
		: SColor(232,
			(irr::u32)(18 + b.acento.getRed() * 0.30f),
			(irr::u32)(20 + b.acento.getGreen() * 0.30f),
			(irr::u32)(28 + b.acento.getBlue() * 0.30f));

	const SColor fillTop = MezclaColorMenu(baseTop, actTop, energy);
	const SColor fillBot = MezclaColorMenu(baseBot, actBot, energy);
	const SColor borderIdle(155, b.acento.getRed(), b.acento.getGreen(), b.acento.getBlue());
	const SColor borderHov(250,
		std::min<irr::u32>(255, b.acento.getRed() + 30),
		std::min<irr::u32>(255, b.acento.getGreen() + 30),
		std::min<irr::u32>(255, b.acento.getBlue() + 30));
	const SColor borderCol = MezclaColorMenu(borderIdle, borderHov, energy);

	const float rad = d * 0.34f;
	if(!PillSDF(cx - half, cy - half, cx + half, cy + half, fillTop, fillBot, borderCol, rad, std::max(1.2f, 1.35f * s), b.principal ? 0.85f : (0.45f + 0.40f * hover), alfa)) {
		RectV(cx - half, cy - half, cx + half, cy + half, fillTop, fillBot);
		Contorno(cx - half, cy - half, cx + half - 1, cy + half - 1, 1, borderCol);
	}

	// Icono vectorial HD de iconos.png
	const SColor icoCol = b.principal
		? SColor((irr::u32)(255 * alfa), 28, 20, 8)
		: MezclaColorMenu(
			SColor((irr::u32)(245 * alfa),
				(irr::u32)(190 + b.acento.getRed() * 0.25f),
				(irr::u32)(192 + b.acento.getGreen() * 0.25f),
				(irr::u32)(204 + b.acento.getBlue() * 0.25f)),
			SColor((irr::u32)(255 * alfa), 255, 255, 255),
			hover);
	IconoAtlas(b.celda, cx, cy, d * 0.56f, icoCol);

	// Etiqueta corta limpia directamente debajo del icono (texto flotante con sombra suave, sin caja)
	if(fMini && !b.etiqueta.empty()) {
		const int w = std::max((int)(54 * s), AnchoTexto(fMini, b.etiqueta) + (int)(10 * s));
		const float h = 17 * s, y0 = cy + b.d * 0.54f + 4 * s;
		const float lx0 = cx - w * 0.5f, lx1 = cx + w * 0.5f;
		const irr::core::recti rLbl((int)lx0, (int)y0, (int)lx1, (int)(y0 + h));
		const irr::core::recti rShad(rLbl.UpperLeftCorner.X + 1, rLbl.UpperLeftCorner.Y + 1, rLbl.LowerRightCorner.X + 1, rLbl.LowerRightCorner.Y + 1);
		const irr::core::recti rShad2(rLbl.UpperLeftCorner.X, rLbl.UpperLeftCorner.Y + 2, rLbl.LowerRightCorner.X, rLbl.LowerRightCorner.Y + 2);
		Texto(fMini, b.etiqueta, rShad2, SColor((irr::u32)(165 * alfa), 4, 6, 12), true);
		Texto(fMini, b.etiqueta, rShad, SColor((irr::u32)(220 * alfa), 6, 8, 14), true);
		const SColor txtHover(255,
			std::min<irr::u32>(255, (irr::u32)(200 + b.acento.getRed() * 0.28f)),
			std::min<irr::u32>(255, (irr::u32)(200 + b.acento.getGreen() * 0.28f)),
			std::min<irr::u32>(255, (irr::u32)(200 + b.acento.getBlue() * 0.28f)));
		const SColor txtCol = MezclaColorMenu(
			SColor((irr::u32)(242 * alfa), 236, 240, 248),
			SColor((irr::u32)(255 * alfa), txtHover.getRed(), txtHover.getGreen(), txtHover.getBlue()),
			energy);
		Texto(fMini, b.etiqueta, rLbl, txtCol, true);

		// Indicador discreto de atajo de teclado en los botones Si / No
		if(pregunta_activa && mainGame && (b.bt == mainGame->btnYes || b.bt == mainGame->btnNo)) {
			const std::wstring hk = (b.bt == mainGame->btnYes) ? L"[Space]" : L"[Del / Esc]";
			const int hw = AnchoTexto(fMini, hk) + (int)(8 * s);
			const float hy0 = y0 + h + 2 * s, hh = 14 * s;
			const SColor hc = (b.bt == mainGame->btnYes)
				? SColor((irr::u32)(215 * alfa), 240, 202, 98)
				: SColor((irr::u32)(190 * alfa), 184, 194, 214);
			Texto(fMini, hk, irr::core::recti((int)(cx - hw * 0.5f), (int)hy0, (int)(cx + hw * 0.5f), (int)(hy0 + hh)), hc, true);
		}
	}
}

BotonMenu ConstruirAccionCarta(irr::gui::IGUIButton* bt, int celda, const ClientCard* c) {
	auto g = mainGame;
	BotonMenu b{};
	b.bt = bt;
	b.celda = celda;
	b.principal = false;

	const SColor cOro(255, 244, 198, 72);
	const SColor cAmbar(255, 244, 162, 66);
	const SColor cCian(255, 92, 198, 255);
	const SColor cAzul(255, 112, 162, 236);
	const SColor cVerde(255, 72, 210, 152);
	const SColor cRojo(255, 242, 88, 94);
	const SColor cIndigo(255, 148, 168, 248);
	const SColor cVioleta(255, 186, 138, 248);
	const SColor cPlata(255, 164, 184, 218);

	const uint32_t tipo = c ? c->type : 0u;
	const uint32_t loc = c ? c->location : 0u;
	const uint32_t pos = c ? c->position : 0u;
	const uint32_t lv = (c && (tipo & TYPE_MONSTER)) ? (c->level & 0xffu) : 0u;

	if(bt == g->btnActivate) {
		b.acento = cOro;
		if((tipo & TYPE_PENDULUM) && loc == LOCATION_HAND) {
			b.etiqueta = Tr(L"Pendulum", L"Péndulo");
			b.titulo = Tr(L"Activate in Pendulum Zone", L"Activar en Zona de Péndulo");
			b.badge = Tr(L"Scale", L"Escala");
			b.ayuda = Tr(
				L"Places this card in a Pendulum Zone to use its Pendulum Effect and set a Pendulum Scale.",
				L"Coloca esta carta en una Zona de Péndulo para activar su efecto de Péndulo y fijar tu Escala.");
		} else if(tipo & TYPE_FIELD) {
			b.etiqueta = Tr(L"Activate", L"Activar");
			b.titulo = Tr(L"Activate Field Spell", L"Activar Mágica de Campo");
			b.badge = Tr(L"Field Zone", L"Zona Campo");
			b.ayuda = Tr(
				L"Activates in the Field Zone and stays active on the board, applying its effect continuously.",
				L"Se activa en la Zona de Campo y permanece en el tablero aplicando su efecto de forma continua.");
		} else if(tipo & TYPE_TRAP) {
			b.etiqueta = Tr(L"Activate", L"Activar");
			b.titulo = Tr(L"Activate Trap", L"Activar Trampa");
			b.badge = Tr(L"Trap · Chain", L"Trampa · Cadena");
			b.ayuda = Tr(
				L"Flips this Trap face-up and triggers its effect (can respond during either player's turn).",
				L"Voltea esta Trampa boca arriba y dispara su efecto (puede responder incluso en el turno rival).");
		} else if(tipo & TYPE_SPELL) {
			b.etiqueta = Tr(L"Activate", L"Activar");
			b.titulo = Tr(L"Activate Spell", L"Activar Mágica");
			if(tipo & TYPE_QUICKPLAY)
				b.badge = Tr(L"Quick-Play", L"Juego Rápido");
			else if(tipo & TYPE_CONTINUOUS)
				b.badge = Tr(L"Continuous", L"Continua");
			else if(tipo & TYPE_EQUIP)
				b.badge = Tr(L"Equip", L"Equipo");
			else
				b.badge = Tr(L"Spell", L"Mágica");
			b.ayuda = Tr(
				L"Plays this Spell card face-up and triggers its effect immediately (starts a Chain).",
				L"Juega esta carta Mágica boca arriba y ejecuta su efecto ahora mismo (inicia una Cadena).");
		} else {
			b.etiqueta = Tr(L"Activate", L"Activar");
			b.titulo = Tr(L"Activate Card Effect", L"Activar efecto");
			b.badge = Tr(L"Effect", L"Efecto");
			b.ayuda = Tr(
				L"Triggers this card's activated effect and adds it to the Chain (check text for costs or limits).",
				L"Dispara el efecto activado de esta carta y lo añade a la Cadena (revisa su texto por costos o límites).");
		}
	} else if(bt == g->btnSummon) {
		b.acento = cAmbar;
		b.badge = Tr(L"1 / Turn", L"1 / Turno");
		if(lv >= 7) {
			b.etiqueta = Tr(L"Tribute", L"Sacrificio");
			b.titulo = Tr(L"Tribute Summon (2 Tributes)", L"Invocación por Sacrificio (2)");
			b.ayuda = Tr(
				L"Level 7+ monster: requires tributing 2 monsters you control. Uses your 1 Normal Summon this turn.",
				L"Monstruo Nivel 7+: requiere sacrificar 2 monstruos tuyos. Usa tu 1 Invocación Normal de este turno.");
		} else if(lv >= 5) {
			b.etiqueta = Tr(L"Tribute", L"Sacrificio");
			b.titulo = Tr(L"Tribute Summon (1 Tribute)", L"Invocación por Sacrificio (1)");
			b.ayuda = Tr(
				L"Level 5–6 monster: requires tributing 1 monster you control. Uses your 1 Normal Summon this turn.",
				L"Monstruo Nivel 5–6: requiere sacrificar 1 monstruo tuyo. Usa tu 1 Invocación Normal de este turno.");
		} else {
			b.etiqueta = Tr(L"Summon", L"Invocar");
			b.titulo = Tr(L"Normal Summon", L"Invocación Normal");
			b.ayuda = Tr(
				L"Summons this monster face-up in Attack Position. You only get 1 Normal Summon or Monster Set per turn.",
				L"Invoca este monstruo boca arriba en Ataque. Solo tienes 1 Invocación Normal (o Colocar monstruo) por turno.");
		}
	} else if(bt == g->btnSPSummon) {
		b.acento = cCian;
		b.etiqueta = Tr(L"Sp. Summon", L"Inv. Especial");
		b.badge = Tr(L"No Limit", L"Sin límite");
		if(tipo & TYPE_LINK)
			b.titulo = Tr(L"Link Summon (Special)", L"Invocación por Enlace (Especial)");
		else if(tipo & TYPE_XYZ)
			b.titulo = Tr(L"Xyz Summon (Special)", L"Invocación Xyz (Especial)");
		else if(tipo & TYPE_SYNCHRO)
			b.titulo = Tr(L"Synchro Summon (Special)", L"Invocación por Sincronía (Especial)");
		else if(tipo & TYPE_FUSION)
			b.titulo = Tr(L"Fusion Summon (Special)", L"Invocación por Fusión (Especial)");
		else
			b.titulo = Tr(L"Special Summon", L"Invocación Especial");
		b.ayuda = Tr(
			L"Summons via card effect or Extra Deck mechanic. Does NOT use your Normal Summon — you can do multiple per turn.",
			L"Invoca por efecto o mecánica del Extra Deck. NO gasta tu Invocación Normal: puedes hacer varias en el mismo turno.");
	} else if(bt == g->btnMSet) {
		b.acento = cAzul;
		b.etiqueta = Tr(L"Set", L"Colocar");
		b.titulo = Tr(L"Normal Set (Face-Down Defense)", L"Colocar monstruo (Defensa boca abajo)");
		b.badge = Tr(L"1 / Turn", L"1 / Turno");
		b.ayuda = Tr(
			L"Places this monster face-down in Defense Position (hides its identity & shields LP). Uses your 1 Normal Summon.",
			L"Coloca este monstruo boca abajo en Defensa (oculta su identidad y protege tus LP). Usa tu 1 Invocación Normal.");
	} else if(bt == g->btnSSet) {
		b.acento = cAzul;
		b.etiqueta = Tr(L"Set", L"Colocar");
		if(tipo & TYPE_TRAP) {
			b.titulo = Tr(L"Set Trap Face-Down", L"Colocar Trampa boca abajo");
			b.badge = Tr(L"Next Turn", L"Sig. turno");
			b.ayuda = Tr(
				L"Places this Trap face-down in Spell/Trap Zone. Traps must be Set first and can activate starting next turn.",
				L"Coloca esta Trampa boca abajo en Zona M/T. Las Trampas siempre se colocan primero y se activan desde el siguiente turno.");
		} else if(tipo & TYPE_QUICKPLAY) {
			b.titulo = Tr(L"Set Quick-Play Spell", L"Colocar Mágica de Juego Rápido");
			b.badge = Tr(L"Next Turn", L"Sig. turno");
			b.ayuda = Tr(
				L"Sets face-down so you can activate it on your opponent's turn (once Set, it cannot activate until next turn).",
				L"La coloca boca abajo para usarla en el turno rival (una vez colocada no puede activarse hasta el siguiente turno).");
		} else {
			b.titulo = Tr(L"Set Spell Face-Down", L"Colocar Mágica boca abajo");
			b.badge = Tr(L"Face-Down", L"Boca abajo");
			b.ayuda = Tr(
				L"Places this Spell face-down in your Spell/Trap Zone to save for later or bluff your opponent.",
				L"Coloca esta Mágica boca abajo en Zona M/T para guardarla o engañar al rival.");
		}
	} else if(bt == g->btnRepos) {
		b.acento = cVerde;
		if(pos & POS_FACEDOWN) {
			b.etiqueta = Tr(L"Flip", L"Voltear");
			b.titulo = Tr(L"Flip Summon", L"Invocación por Volteo");
			b.badge = Tr(L"Free", L"No gasta Normal");
			b.ayuda = Tr(
				L"Flips this face-down monster into face-up Attack Position and triggers FLIP effects. Does NOT use your Normal Summon.",
				L"Voltea este monstruo a Ataque boca arriba y dispara efectos de VOLTEO. NO gasta tu Invocación Normal.");
		} else if(pos & POS_ATTACK) {
			b.etiqueta = Tr(L"Defense", L"A Defensa");
			b.titulo = Tr(L"Switch to Defense Position", L"Cambiar a Defensa");
			b.badge = Tr(L"Uses DEF", L"Usa DEF");
			b.ayuda = Tr(
				L"Switches to Defense Position: cannot attack, but uses DEF in battle and prevents normal battle damage to your LP.",
				L"Pasa a posición de Defensa: no puede atacar, pero usa su DEF en batalla y evita el daño normal a tus LP.");
		} else {
			b.etiqueta = Tr(L"Attack Pos", L"A Ataque");
			b.titulo = Tr(L"Switch to Attack Position", L"Cambiar a Ataque");
			b.badge = Tr(L"Uses ATK", L"Usa ATK");
			b.ayuda = Tr(
				L"Switches to Attack Position so this monster can declare attacks during your Battle Phase (uses ATK).",
				L"Pasa a posición de Ataque para poder declarar ataques durante tu Battle Phase (usa su ATK).");
		}
	} else if(bt == g->btnAttack) {
		b.acento = cRojo;
		b.etiqueta = Tr(L"Attack", L"Atacar");
		b.titulo = Tr(L"Declare Attack", L"Declarar ataque");
		b.badge = Tr(L"Battle", L"Batalla");
		b.ayuda = Tr(
			L"Attacks an opponent's monster (higher ATK wins and deals the difference) or hits LP directly if their field is empty.",
			L"Ataca a un monstruo rival (gana el mayor ATK e inflige la diferencia) o ataca directo a sus LP si no tiene monstruos.");
	} else if(bt == g->btnShowList) {
		b.acento = cIndigo;
		b.etiqueta = Tr(L"View", L"Ver cartas");
		b.titulo = Tr(L"Inspect Pile / Materials", L"Ver cartas de esta zona");
		b.badge = Tr(L"Inspect", L"Consultar");
		b.ayuda = Tr(
			L"Opens the full list of cards stored here (Graveyard, Extra Deck, Banished zone, or Xyz Overlay Materials).",
			L"Abre la lista completa de cartas en esta pila (Cementerio, Extra Deck, Destierro o materiales Xyz debajo).");
	} else if(bt == g->btnOperation) {
		b.acento = cVioleta;
		b.etiqueta = Tr(L"Apply", L"Aplicar");
		b.titulo = Tr(L"Special Action / Effect", L"Acción / efecto especial");
		b.badge = Tr(L"Action", L"Acción");
		b.ayuda = Tr(
			L"Performs this card's special action or built-in operation.",
			L"Ejecuta la acción u operación especial de esta carta.");
	} else {
		b.acento = cPlata;
		b.etiqueta = bt && bt->getText() ? std::wstring(bt->getText()) : Tr(L"Reset", L"Reiniciar");
		b.titulo = b.etiqueta;
		b.badge = Tr(L"Action", L"Acción");
		b.ayuda = Tr(L"Resets the current selection or card state.", L"Reinicia la selección o estado actual.");
	}
	return b;
}

void ArmarMenuCarta(float s) {
	auto g = mainGame;
	menu_botones.clear();
	menu_bandeja = irr::core::recti();
	struct Par { irr::gui::IGUIButton* bt; int celda; };
	const Par pares[] = { { g->btnActivate, 42 }, { g->btnSummon, 43 }, { g->btnSPSummon, 44 }, { g->btnMSet, 45 }, { g->btnSSet, 45 },
		{ g->btnRepos, 46 }, { g->btnAttack, 47 }, { g->btnShowList, 48 }, { g->btnOperation, 49 }, { g->btnReset, 50 } };
	const ClientCard* clicked = g->dField.clicked_card;
	for(const auto& p : pares)
		if(p.bt && p.bt->isVisible())
			menu_botones.push_back(ConstruirAccionCarta(p.bt, p.celda, clicked));
	const int n = (int)menu_botones.size();
	if(n == 0)
		return;

	const float d = 40 * s, paso = 84 * s;
	const float padX = 44 * s, padTop = 26 * s, padBot = 36 * s;
	const float trayW = (n - 1) * paso + padX * 2.f;

	float cx = (float)menu_rect.getCenter().X;
	float cy = (float)menu_rect.LowerRightCorner.Y - d * 0.9f;
	vector2df q[4];
	if(clicked && EsquinasCampo(clicked, q)) {
		cx = (q[0].X + q[1].X + q[2].X + q[3].X) / 4.f;
		const float arriba = std::min(std::min(q[0].Y, q[1].Y), std::min(q[2].Y, q[3].Y));
		cy = std::max(padTop + 14 * s, arriba - padBot - 8 * s);
	}
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float halfTray = trayW * 0.5f;
	cx = std::max(halfTray + 10 * s, std::min(cx, W - halfTray - 10 * s));
	cy = std::max(padTop + 10 * s, std::min(cy, H - padBot - 10 * s));

	const float x0 = cx - (n - 1) * paso * 0.5f;
	for(int i = 0; i < n; ++i) {
		auto& b = menu_botones[i];
		b.cx = x0 + i * paso;
		b.cy = cy;
		b.d = d;
		// Hitbox generosa que cubre tanto el icono como la etiqueta inferior
		b.hitbox = irr::core::recti(
			(int)(b.cx - paso * 0.48f),
			(int)(b.cy - d * 0.62f),
			(int)(b.cx + paso * 0.48f),
			(int)(b.cy + d * 0.54f + 26 * s));
	}
	menu_bandeja = irr::core::recti(
		(int)(cx - halfTray),
		(int)(cy - padTop),
		(int)(cx + halfTray),
		(int)(cy + padBot));
}

void DibujarTooltipAccion(const BotonMenu& b, float alfa, float s) {
	if(!fMini || b.ayuda.empty() || alfa <= 0.02f)
		return;
	auto g = mainGame;
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;

	const float tipW = std::min(W - 24 * s, 276 * s);
	const float padX = 12 * s, padY = 9 * s, barW = 3.f * s;
	const float textXOff = padX + barW + 6 * s;
	const int wrapW = std::max(80, (int)(tipW - textXOff - padX));
	const auto lineas = Envolver(fMini, b.ayuda, wrapW);

	const int lhBase = (int)fMini->getDimensionustring(irr::core::ustring(L"Ag")).Height;
	const float lh = std::max(14.f * s, (float)lhBase * 1.18f);
	const float hdrH = std::max(18.f * s, lh + 2 * s);
	const float tipH = padY * 2.f + hdrH + 4 * s + (float)lineas.size() * lh;

	// Centrado sobre el boton; arriba de la bandeja si cabe, si no debajo
	float x0 = b.cx - tipW * 0.5f;
	x0 = std::max(10 * s, std::min(x0, W - tipW - 10 * s));
	const float x1 = x0 + tipW;
	float y0 = (float)menu_bandeja.UpperLeftCorner.Y - tipH - 8 * s;
	if(y0 < 8 * s)
		y0 = std::min(H - tipH - 8 * s, (float)menu_bandeja.LowerRightCorner.Y + 8 * s);
	const float y1 = y0 + tipH;

	const SColor borderCol(195, b.acento.getRed(), b.acento.getGreen(), b.acento.getBlue());
	if(!PanelVidrio(x0, y0, x1, y1, SColor(206, 15, 19, 32), SColor(232, 9, 12, 22), borderCol, 9.f, alfa, 0.95f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(242 * alfa), 16, 20, 32), SColor((irr::u32)(246 * alfa), 10, 12, 22));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, borderCol);
	}

	// Barra vertical de color semantico a la izquierda del tooltip
	const float bx0 = x0 + 6 * s;
	if(!PillSDF(bx0, y0 + 7 * s, bx0 + barW, y1 - 7 * s, b.acento, Oscuro(b.acento, 0.68f), SColor(0, 0, 0, 0), 1.5f * s, 0.f, 0.f, alfa))
		RectV(bx0, y0 + 7 * s, bx0 + barW, y1 - 7 * s, b.acento, Oscuro(b.acento, 0.68f));

	// Badge rapido arriba a la derecha (ej. "1 / Turno", "Sin limite", "Batalla")
	float titleRight = x1 - padX;
	if(!b.badge.empty()) {
		const int bw = AnchoTexto(fMini, b.badge) + (int)(12 * s);
		const float bh = 16 * s;
		const float px1 = x1 - padX, px0 = px1 - (float)bw;
		const float py0 = y0 + padY + (hdrH - bh) * 0.5f;
		const SColor chipTop(175,
			(irr::u32)(24 + b.acento.getRed() * 0.30f),
			(irr::u32)(26 + b.acento.getGreen() * 0.30f),
			(irr::u32)(36 + b.acento.getBlue() * 0.30f));
		const SColor chipBot(195,
			(irr::u32)(14 + b.acento.getRed() * 0.18f),
			(irr::u32)(16 + b.acento.getGreen() * 0.18f),
			(irr::u32)(24 + b.acento.getBlue() * 0.18f));
		const SColor chipBdr(190, b.acento.getRed(), b.acento.getGreen(), b.acento.getBlue());
		if(!PillSDF(px0, py0, px1, py0 + bh, chipTop, chipBot, chipBdr, 5.f * s, std::max(1.f, s), 0.35f, alfa)) {
			RectV(px0, py0, px1, py0 + bh, chipTop, chipBot);
			Contorno(px0, py0, px1 - 1, py0 + bh - 1, 1, chipBdr);
		}
		Texto(fMini, b.badge, irr::core::recti((int)px0, (int)py0, (int)px1, (int)(py0 + bh)),
			  SColor((irr::u32)(255 * alfa), 248, 246, 238), true);
		titleRight = px0 - 6 * s;
	}

	// Titulo de la accion
	const SColor titleCol((irr::u32)(255 * alfa),
		std::min<irr::u32>(255, (irr::u32)(175 + b.acento.getRed() * 0.35f)),
		std::min<irr::u32>(255, (irr::u32)(175 + b.acento.getGreen() * 0.35f)),
		std::min<irr::u32>(255, (irr::u32)(175 + b.acento.getBlue() * 0.35f)));
	Texto(fMini, b.titulo,
		  irr::core::recti((int)(x0 + textXOff), (int)(y0 + padY), (int)titleRight, (int)(y0 + padY + hdrH)),
		  titleCol, false);

	// Explicacion amigable para jugadores nuevos
	float ly = y0 + padY + hdrH + 4 * s;
	const SColor bodyCol((irr::u32)(238 * alfa), 224, 230, 244);
	for(const auto& linea : lineas) {
		Texto(fMini, linea,
			  irr::core::recti((int)(x0 + textXOff), (int)ly, (int)(x1 - padX), (int)(ly + lh)),
			  bodyCol, false);
		ly += lh;
	}
}

void ArmarPregunta(float s) {
	auto g = mainGame;
	menu_botones.clear();
	menu_bandeja = irr::core::recti();
	const float W = (float)g->driver->getScreenSize().Width, H = (float)g->driver->getScreenSize().Height;
	const float ancho = 360 * s;
	const std::wstring msg = g->stQMessage ? g->stQMessage->getText() : L"";
	const auto lineas = fPan ? Envolver(fPan, msg, (int)(ancho - 40 * s)) : std::vector<std::wstring>{ msg };
	const float lh = 20 * s;
	const float alto = 46 * s + lineas.size() * lh + 114 * s;
	// si es para responder en cadena, la carta que se activo va a la derecha y la pregunta se corre
	uint32_t code = 0;
	if(g->dInfo.curMsg == MSG_SELECT_CHAIN && !g->dField.chains.empty())
		code = g->dField.chains.back().code;
	if(code != pregunta_code) {
		pregunta_code = code;
		pregunta_rich.Invalidate();
		pregunta_scroll = pregunta_scroll_obj = 0;
		pregunta_dragging_scroll = false;
	}
	const float ancho_carta = code ? 380 * s : 0, sep = code ? 14 * s : 0;
	const float x0 = W * 0.5f - (ancho + sep + ancho_carta) / 2, y0 = H * 0.42f - alto / 2;
	if(code) {
		const float cy0 = std::max(10.f, H * 0.42f - 170 * s);
		pregunta_carta = irr::core::recti((int)(x0 + ancho + sep), (int)cy0, (int)(x0 + ancho + sep + ancho_carta), (int)(cy0 + 340 * s));
	} else
		pregunta_carta = irr::core::recti();
	pregunta_caja = irr::core::recti((int)x0, (int)y0, (int)(x0 + ancho), (int)(y0 + alto));
	const float by = y0 + alto - 64 * s;
	const float bx = x0 + ancho / 2;

	auto addYN = [&](irr::gui::IGUIButton* bt, int celda, bool principal, SColor acento, const wchar_t* lbl, float cx) {
		BotonMenu b{};
		b.bt = bt;
		b.celda = celda;
		b.principal = principal;
		b.acento = acento;
		b.etiqueta = lbl;
		b.cx = cx;
		b.cy = by;
		b.d = 38 * s;
		b.hitbox = irr::core::recti((int)(cx - 38 * s), (int)(by - 24 * s), (int)(cx + 38 * s), (int)(by + 48 * s));
		menu_botones.push_back(b);
	};
	addYN(g->btnYes, 51, true, SColor(255, 240, 196, 76), Tr(L"Yes", L"Sí"), bx - 64 * s);
	addYN(g->btnNo, 52, false, SColor(255, 154, 168, 198), Tr(L"No", L"No"), bx + 64 * s);
}

void DibujarCartaPregunta(float a, float s) {
	if(!pregunta_code || pregunta_carta.getWidth() <= 0)
		return;
	auto g = mainGame;
	FuentesPanel();
	const auto& R = pregunta_carta;
	const float x0 = (float)R.UpperLeftCorner.X, y0 = (float)R.UpperLeftCorner.Y, x1 = (float)R.LowerRightCorner.X, y1 = (float)R.LowerRightCorner.Y;
	FondoPanel(x0, y0, x1, y1, a);
	// la carta a la izquierda
	const float cw = 112 * s, ch = cw * 1.46f, cx0 = x0 + 12 * s, cy0 = y0 + 12 * s;
	if(auto tex = g->imageManager.GetTextureCard(pregunta_code, imgType::ART)) {
		CartaPanel3D(2, tex, cx0, cy0, cw, ch, pregunta_code, a, false, 1.02f, true);
	}
	// nombre y aviso al lado de la carta
	const float tx0 = cx0 + cw + 10 * s;
	if(fNom) {
		const auto nombre = gDataManager->GetName(pregunta_code);
		const auto lineas = Envolver(fNom, std::wstring(nombre.data(), nombre.size()), (int)(x1 - tx0 - 10 * s));
		float y = cy0;
		for(const auto& l : lineas) {
			Texto(fNom, l, irr::core::recti((int)tx0, (int)y, (int)(x1 - 8 * s), (int)(y + 24 * s)), SColor((irr::u32)(255 * a), 255, 210, 100));
			y += 24 * s;
		}
		if(fMini)
			Texto(fMini, Tr(L"Activating: respond?", L"Se está activando: ¿respondes?"), irr::core::recti((int)tx0, (int)(y + 4 * s), (int)(x1 - 8 * s), (int)(y + 22 * s)), SColor((irr::u32)(220 * a), 200, 205, 215));
	}
	// efecto completo abajo (con rueda lineal del raton o arrastre de barra)
	if(!fTexto)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const irr::core::recti rt((int)(x0 + 14 * s), (int)(cy0 + ch + 10 * s), (int)(x1 - 20 * s), (int)(y1 - 10 * s));
	const auto txtv = gDataManager->GetText(pregunta_code);
	const std::wstring txt(txtv.data(), txtv.size());
	float totalH = 0.f, lhF = 16.f;
	PrepareRichCardText(pregunta_rich, fTexto, pregunta_code, txt, rt.getWidth(), 1.08f, totalH, lhF);
	pregunta_line_h = lhF;
	pregunta_view_h = (float)rt.getHeight();
	pregunta_max_scroll = std::max(0.f, totalH - rt.getHeight());
	pregunta_scroll_obj = std::max(0.f, std::min(pregunta_scroll_obj, pregunta_max_scroll));
	if(pregunta_dragging_scroll)
		pregunta_scroll = pregunta_scroll_obj;
	else
		pregunta_scroll += (pregunta_scroll_obj - pregunta_scroll) * std::min(1.f, dt / 80.f);
	const bool allowKwHover = !IsSettingsOpen() && !IsFileSaveOpen() && !pregunta_dragging_scroll;
	DrawRichCardText(pregunta_rich, fTexto, rt, pregunta_carta, pregunta_scroll, a, SColor(255, 240, 242, 248), lhF, allowKwHover);
	if(pregunta_max_scroll > 0) {
		const float sx = x1 - 9 * s, sy0 = (float)rt.UpperLeftCorner.Y, sy1 = (float)rt.LowerRightCorner.Y;
		const float pad = std::max(6.f, 7.f * s);
		pregunta_scroll_track = irr::core::recti((int)(sx - pad), (int)sy0, (int)(sx + pad), (int)sy1);
		const auto mpos = g->device->getCursorControl()->getPosition();
		const bool sbHov = pregunta_dragging_scroll || pregunta_scroll_track.isPointInside(mpos);
		const float halfW = sbHov ? std::max(2.5f, 2.5f * s) : std::max(1.5f, 1.5f * s);
		const float th = sy1 - sy0;
		const float h = std::max(20.f, th * rt.getHeight() / std::max(1.f, (float)rt.getHeight() + pregunta_max_scroll));
		const float pos = sy0 + (th - h) * (pregunta_scroll / pregunta_max_scroll);
		RectV(sx - halfW, sy0, sx + halfW, sy1, SColor((irr::u32)((sbHov ? 95 : 65) * a), 185, 195, 215), SColor((irr::u32)((sbHov ? 95 : 65) * a), 185, 195, 215));
		RectV(sx - halfW, pos, sx + halfW, pos + h,
			  sbHov ? SColor((irr::u32)(245 * a), 248, 212, 104) : SColor((irr::u32)(220 * a), 232, 192, 92),
			  sbHov ? SColor((irr::u32)(245 * a), 214, 166, 56) : SColor((irr::u32)(220 * a), 192, 148, 52));
	} else {
		pregunta_scroll_track = irr::core::recti(0, 0, 0, 0);
		pregunta_dragging_scroll = false;
	}
}

void DibujarPregunta(float dt, float s) {
	auto g = mainGame;
	pregunta_t = std::min(1.f, pregunta_t + dt / 180.f);
	const float a = easeOutCubic(pregunta_t);
	const auto& R = pregunta_caja;
	const float x0 = (float)R.UpperLeftCorner.X, y0 = (float)R.UpperLeftCorner.Y + (1 - a) * 18 * s;
	const float x1 = (float)R.LowerRightCorner.X, y1 = (float)R.LowerRightCorner.Y + (1 - a) * 18 * s;
	// velo oscuro detras, panel de vidrio esmerilado con filo dorado y brillo arriba
	RectV(0, 0, (float)g->driver->getScreenSize().Width, (float)g->driver->getScreenSize().Height, SColor((irr::u32)(75 * a), 0, 0, 0), SColor((irr::u32)(85 * a), 0, 0, 0));
	Brillo({ (x0 + x1) / 2, y0 }, (x1 - x0) * 0.9f, escala(SColor(255, 255, 190, 60), 0.12f * a));
	FondoPanel(x0, y0, x1, y1, a);
	Linea(x0 + 16 * s, y0 + 34 * s, x1 - 16 * s, y0 + 34 * s, 1, SColor((irr::u32)(150 * a), 215, 170, 60));
	const std::wstring titulo = g->wQuery->getText();
	if(fNom)
		Texto(fNom, titulo, irr::core::recti((int)x0, (int)(y0 + 6 * s), (int)x1, (int)(y0 + 32 * s)), SColor((irr::u32)(255 * a), 255, 210, 100), true);
	const std::wstring msg = g->stQMessage ? g->stQMessage->getText() : L"";
	if(fPan) {
		const auto lineas = Envolver(fPan, msg, (int)(x1 - x0 - 40 * s));
		float y = y0 + 44 * s;
		for(const auto& l : lineas) {
			Texto(fPan, l, irr::core::recti((int)x0 + 10, (int)y, (int)x1 - 10, (int)(y + 20 * s)), SColor((irr::u32)(255 * a), 238, 234, 222), true);
			y += 20 * s;
		}
	}
	DibujarCartaPregunta(a, s);
}

// ---------------------------------------------------------------------------
// Selector moderno de efectos / opciones (reemplaza wOptions legacy gris)
// ---------------------------------------------------------------------------
struct OpcionItem {
	size_t idx = 0;
	std::vector<std::wstring> lineas;
	float relY = 0.f;
	float h = 44.f;
	irr::core::recti rect; // rectangulo clicable visible (recortado contra la lista)
};

struct OpcionesUI {
	bool activo = false;
	float t = 0.f;
	int focus = 0;
	int pressed = -1;
	bool cancelPressed = false;
	float scroll = 0.f;
	float scroll_obj = 0.f;
	float max_scroll = 0.f;
	float view_h = 200.f;
	bool dragging_scroll = false;
	irr::core::recti modal_rect;
	irr::core::recti list_rect;
	irr::core::recti scroll_track;
	irr::core::recti cancel_rect;
	std::vector<OpcionItem> items;
	std::vector<float> hover;
	irr::core::vector2di last_mouse{ -1, -1 };
} OPT;

bool EstaCerrando(irr::gui::IGUIElement* el) {
	if(!el || !mainGame)
		return false;
	for(const auto& f : mainGame->fadingList) {
		if(f.guiFading == el && !f.isFadein)
			return true;
	}
	return false;
}

void OcultarVentanaConFade(irr::gui::IGUIElement* el) {
	if(!el || !mainGame)
		return;
	OcultarOriginal(el);
	for(auto& f : mainGame->fadingList) {
		if(f.guiFading == el && f.fadingSize.UpperLeftCorner.X > -5000) {
			const irr::core::vector2di off(-20000, 0);
			f.fadingSize += off;
			f.fadingUL += off;
			f.fadingLR += off;
		}
	}
}

bool OpcionesCancelables() {
	auto g = mainGame;
	if(!g)
		return false;
	const auto m = g->dInfo.curMsg;
	return m == MSG_SELECT_IDLECMD || m == MSG_SELECT_BATTLECMD ||
		   (m == MSG_SELECT_CHAIN && !g->dField.chain_forced);
}

void ConfirmarOpcion(size_t idx) {
	auto g = mainGame;
	if(!OPT.activo || !g || EstaCerrando(g->wOptions))
		return;
	if(idx >= g->dField.select_options.size())
		return;
	if(!SonidoUltra("action_select", 45.f))
		SonidoMomento("boton_raton");
	g->dField.selected_option = idx;
	g->dField.SetResponseSelectedOption();
}

void CancelarOpciones() {
	auto g = mainGame;
	if(!OPT.activo || !g || EstaCerrando(g->wOptions) || !OpcionesCancelables())
		return;
	if(!SonidoUltra("ui_cancel", 55.f))
		SonidoMomento("boton_raton");
	g->dField.CancelOrFinish();
}

void AsegurarFocoVisibleOpciones() {
	if(OPT.focus < 0 || OPT.focus >= (int)OPT.items.size() || OPT.max_scroll <= 0.f)
		return;
	const auto& it = OPT.items[(size_t)OPT.focus];
	if(it.relY < OPT.scroll_obj)
		OPT.scroll_obj = it.relY;
	else if(it.relY + it.h > OPT.scroll_obj + OPT.view_h)
		OPT.scroll_obj = it.relY + it.h - OPT.view_h;
	OPT.scroll_obj = std::max(0.f, std::min(OPT.scroll_obj, OPT.max_scroll));
}

irr::core::recti ClipRectMenu(const irr::core::recti& a, const irr::core::recti& b) {
	irr::core::recti r = a;
	r.clipAgainst(b);
	return r;
}

void DibujarOpciones(float dt, float s) {
	auto g = mainGame;
	if(!g || !g->wOptions)
		return;
	const auto& opts = g->dField.select_options;
	const size_t n = opts.size();
	if(n == 0)
		return;

	OPT.t = std::min(1.f, OPT.t + dt / 190.f);
	const float a = easeOutCubic(OPT.t);
	if(OPT.hover.size() != n)
		OPT.hover.assign(n, 0.f);
	if(OPT.focus < 0 || OPT.focus >= (int)n)
		OPT.focus = 0;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const auto raton = g->device->getCursorControl()->getPosition();
	const bool ratonSeMovio = (raton != OPT.last_mouse);
	OPT.last_mouse = raton;

	auto* fBody = fTexto ? fTexto : (fPan ? fPan : fMini);
	const float lh = fBody ? std::max(16.f * s, (float)fBody->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.18f) : 18.f * s;

	const float modalW = std::min(W * 0.72f, 520.f * s);
	const float padX = 18.f * s;
	const float badgeColW = 36.f * s;
	const float rightPadItem = 28.f * s;
	const float scrollbarSpace = 14.f * s;

	// Mostrar cabecera de carta si estamos eligiendo entre multiples efectos de una carta concreta
	const uint32_t cardCode = (g->dInfo.curMsg != MSG_SELECT_OPTION && g->dField.command_card && g->dField.command_card->code)
		? g->dField.command_card->code
		: 0u;

	const float headerH = 44.f * s;
	const float cardStripH = cardCode ? 54.f * s : 0.f;
	const float footerH = 42.f * s;
	const float itemGap = 8.f * s;

	// Medir todas las opciones con wrap completo (sin cortar nunca el texto)
	const float contentBaseW = modalW - padX * 2.f - scrollbarSpace;
	const int wrapW = std::max(140, (int)(contentBaseW - badgeColW - rightPadItem - 14.f * s));
	OPT.items.resize(n);
	float totalH = 0.f;
	for(size_t i = 0; i < n; ++i) {
		auto& it = OPT.items[i];
		it.idx = i;
		const auto sv = gDataManager->GetDesc(opts[i], g->dInfo.compat_mode);
		std::wstring txt(sv.data(), sv.size());
		if(txt.empty())
			txt = epro::format(L"{} {}", Tr(L"Effect", L"Efecto"), i + 1);
		it.lineas = fBody ? Envolver(fBody, txt, wrapW) : std::vector<std::wstring>{ txt };
		if(it.lineas.empty())
			it.lineas.push_back(txt);
		it.relY = totalH;
		it.h = std::max(42.f * s, (float)it.lineas.size() * lh + 18.f * s);
		totalH += it.h + (i + 1 < n ? itemGap : 0.f);
	}

	const float maxListH = std::min(H * 0.52f, 332.f * s);
	const float listH = std::min(totalH, maxListH);
	const float modalH = headerH + cardStripH + 10.f * s + listH + 10.f * s + footerH;
	const float slideY = (1.f - a) * 16.f * s;

	const float x0 = W * 0.5f - modalW * 0.5f;
	const float y0 = std::max(84.f * s, H * 0.50f - modalH * 0.5f) + slideY;
	const float x1 = x0 + modalW;
	const float y1 = y0 + modalH;
	OPT.modal_rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);

	// 1) Velo oscuro + panel Glassmorphism GPU
	RectV(0, 0, W, H, SColor((irr::u32)(90 * a), 2, 4, 10), SColor((irr::u32)(110 * a), 2, 4, 10));
	Brillo({ (x0 + x1) * 0.5f, y0 + 18.f * s }, modalW * 0.85f, escala(SColor(255, 240, 196, 78), 0.14f * a));

	if(!PanelVidrio(x0, y0, x1, y1, SColor(196, 14, 19, 34), SColor(228, 8, 11, 20), SColor((irr::u32)(210 * a), 232, 188, 78), 14.f, a, 0.98f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(242 * a), 14, 18, 30), SColor((irr::u32)(248 * a), 8, 10, 18));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(205 * a), 232, 188, 78));
	}

	// 2) Cabecera con titulo y contador de opciones
	std::wstring titulo = g->wOptions->getText() ? std::wstring(g->wOptions->getText()) : L"";
	if(titulo.empty())
		titulo = Tr(L"Select an effect", L"Selecciona un efecto");
	const std::wstring badgeCnt = epro::format(L"{} {}", n, n == 1 ? Tr(L"option", L"opción") : Tr(L"options", L"opciones"));
	const float cntW = fMini ? std::max(64.f * s, (float)AnchoTexto(fMini, badgeCnt) + 18.f * s) : 72.f * s;
	const float cntX1 = x1 - padX, cntX0 = cntX1 - cntW;
	const float cntY0 = y0 + 11.f * s, cntY1 = y0 + 31.f * s;

	if(!PillSDF(cntX0, cntY0, cntX1, cntY1, SColor(145, 34, 42, 66), SColor(175, 20, 26, 42), SColor(135, 214, 176, 82), 10.f * s, std::max(1.f, s), 0.35f, a))
		RectV(cntX0, cntY0, cntX1, cntY1, SColor((irr::u32)(185 * a), 28, 34, 52), SColor((irr::u32)(205 * a), 18, 22, 36));
	if(fMini)
		Texto(fMini, badgeCnt, irr::core::recti((int)cntX0, (int)cntY0, (int)cntX1, (int)cntY1), SColor((irr::u32)(235 * a), 238, 212, 134), true);

	if(fNom) {
		const irr::core::recti rt((int)(x0 + padX), (int)(y0 + 7.f * s), (int)(cntX0 - 10.f * s), (int)(y0 + headerH - 4.f * s));
		auto* fTit = AnchoTexto(fNom, titulo) > rt.getWidth() && fPan ? fPan : fNom;
		Texto(fTit, titulo, rt, SColor((irr::u32)(255 * a), 252, 224, 132), false, &rt);
	}
	RectH(x0 + padX, y0 + headerH - 1.f, x1 - padX, y0 + headerH + 0.5f * s, SColor((irr::u32)(155 * a), 232, 188, 78), SColor((irr::u32)(20 * a), 232, 188, 78));

	// 3) Franja de identidad de la carta (si proviene de una carta con varios efectos)
	float cursorY = y0 + headerH + 8.f * s;
	if(cardCode) {
		const float sx0 = x0 + padX, sx1 = x1 - padX;
		const float sy0 = cursorY, sy1 = sy0 + cardStripH - 8.f * s;
		if(!PillSDF(sx0, sy0, sx1, sy1, SColor(125, 22, 28, 46), SColor(155, 13, 17, 28), SColor(90, 172, 192, 228), 10.f * s, std::max(1.f, s), 0.30f, a))
			RectV(sx0, sy0, sx1, sy1, SColor((irr::u32)(165 * a), 20, 26, 42), SColor((irr::u32)(185 * a), 12, 16, 28));
		const float thumbH = sy1 - sy0 - 8.f * s;
		const float thumbW = thumbH * CARD_IMG_WIDTH_F / CARD_IMG_HEIGHT_F;
		const float tx0 = sx0 + 8.f * s, ty0 = sy0 + 4.f * s;
		if(auto* tex = g->imageManager.GetTextureCard(cardCode, imgType::ART)) {
			const vector2df q[4] = { { tx0, ty0 }, { tx0 + thumbW, ty0 }, { tx0, ty0 + thumbH }, { tx0 + thumbW, ty0 + thumbH } };
			Quad(tex, q, SColor((irr::u32)(255 * a), 255, 255, 255), false);
			Contorno(tx0, ty0, tx0 + thumbW - 1, ty0 + thumbH - 1, 1, SColor((irr::u32)(185 * a), 232, 188, 78));
		}
		const float nameX0 = tx0 + thumbW + 10.f * s;
		const auto nv = gDataManager->GetName(cardCode);
		const std::wstring cardName(nv.data(), nv.size());
		if(fPan) {
			const irr::core::recti rn((int)nameX0, (int)(sy0 + 4.f * s), (int)(sx1 - 10.f * s), (int)(sy0 + 24.f * s));
			Texto(fPan, cardName, rn, SColor((irr::u32)(255 * a), 248, 246, 238), false, &rn);
		}
		if(fMini) {
			const irr::core::recti rs((int)nameX0, (int)(sy0 + 23.f * s), (int)(sx1 - 10.f * s), (int)(sy1 - 3.f * s));
			Texto(fMini, Tr(L"Choose which effect of this card to activate", L"Elige qué efecto de esta carta quieres activar"),
				  rs, SColor((irr::u32)(205 * a), 174, 190, 220), false, &rs);
		}
		cursorY += cardStripH;
	}

	// 4) Lista scrollable de tarjetas de efecto
	const float listX0 = x0 + padX;
	const float listX1 = x1 - padX - (totalH > listH + 1.f ? scrollbarSpace : 0.f);
	const float listY0 = cursorY;
	const float listY1 = listY0 + listH;
	OPT.list_rect = irr::core::recti((int)listX0, (int)listY0, (int)listX1, (int)listY1);
	OPT.view_h = listH;
	OPT.max_scroll = std::max(0.f, totalH - listH);
	OPT.scroll_obj = std::max(0.f, std::min(OPT.scroll_obj, OPT.max_scroll));
	if(OPT.dragging_scroll)
		OPT.scroll = OPT.scroll_obj;
	else
		OPT.scroll += (OPT.scroll_obj - OPT.scroll) * std::min(1.f, dt / 70.f);

	const SColor cOro(255, 242, 198, 76);
	for(size_t i = 0; i < n; ++i) {
		auto& it = OPT.items[i];
		const float iy0 = listY0 + it.relY - OPT.scroll;
		const float iy1 = iy0 + it.h;
		if(iy1 < listY0 || iy0 > listY1) {
			it.rect = irr::core::recti();
			continue;
		}
		const irr::core::recti fullR((int)listX0, (int)iy0, (int)listX1, (int)iy1);
		const irr::core::recti visR = ClipRectMenu(fullR, OPT.list_rect);
		it.rect = visR;
		if(visR.getHeight() <= 0)
			continue;

		const bool hov = visR.isPointInside(raton);
		if(hov && ratonSeMovio)
			OPT.focus = (int)i;
		const bool focused = (OPT.focus == (int)i);
		const bool activoCard = hov || focused;
		OPT.hover[i] = clamp01(OPT.hover[i] + (activoCard ? dt / 65.f : -dt / 120.f));
		const float he = easeOutCubic(OPT.hover[i]);
		const bool pressed = (OPT.pressed == (int)i) && hov;

		const float kItem = clamp01((OPT.t * 190.f - std::min<size_t>(i, 6) * 20.f) / 140.f);
		const float aItem = a * easeOutCubic(kItem);

		const float dx0 = (float)visR.UpperLeftCorner.X;
		const float dy0 = (float)visR.UpperLeftCorner.Y + (pressed ? 1.f * s : 0.f);
		const float dx1 = (float)visR.LowerRightCorner.X;
		const float dy1 = (float)visR.LowerRightCorner.Y + (pressed ? 1.f * s : 0.f);

		const SColor fillTop = MezclaColorMenu(SColor(172, 22, 28, 44), SColor(226, 62, 50, 26), he);
		const SColor fillBot = MezclaColorMenu(SColor(198, 13, 17, 29), SColor(236, 36, 28, 16), he);
		const SColor borderC = MezclaColorMenu(SColor(95, 132, 152, 192), SColor(245, 248, 212, 104), he);

		if(he > 0.02f)
			Brillo({ (dx0 + dx1) * 0.5f, (dy0 + dy1) * 0.5f }, (dx1 - dx0) * 0.45f, escala(cOro, 0.12f * he * aItem));

		if(!PillSDF(dx0, dy0, dx1, dy1, fillTop, fillBot, borderC, 10.f * s, std::max(1.f, (1.0f + 0.45f * he) * s), 0.38f + 0.35f * he, aItem)) {
			RectV(dx0, dy0, dx1, dy1, fillTop, fillBot);
			Contorno(dx0, dy0, dx1 - 1, dy1 - 1, 1, borderC);
		}

		// Acento vertical izquierdo al enfocar
		if(he > 0.04f && (dy1 - dy0) > 12.f * s) {
			const float ah = (dy1 - dy0) * 0.56f;
			const float midY = (dy0 + dy1) * 0.5f;
			if(!PillSDF(dx0 + 4.f * s, midY - ah * 0.5f, dx0 + 7.f * s, midY + ah * 0.5f,
						SColor(255, 255, 228, 130), SColor(255, 220, 166, 48), SColor(0, 0, 0, 0), 1.5f * s, 0.f, 0.f, aItem * he))
				RectV(dx0 + 4.f * s, midY - ah * 0.5f, dx0 + 7.f * s, midY + ah * 0.5f, SColor((irr::u32)(255 * he * aItem), 248, 210, 96), SColor((irr::u32)(255 * he * aItem), 212, 156, 44));
		}

		// Badge numerico de atajo (1..9) centrado verticalmente en la tarjeta
		const float cyCard = (iy0 + iy1) * 0.5f;
		const float bSize = 24.f * s;
		const float bx0 = listX0 + 13.f * s, bx1 = bx0 + bSize;
		const float by0 = cyCard - bSize * 0.5f, by1 = cyCard + bSize * 0.5f;
		if(by0 >= listY0 - 2.f && by1 <= listY1 + 2.f) {
			const SColor bTop = MezclaColorMenu(SColor(165, 30, 38, 58), SColor(248, 246, 204, 84), he);
			const SColor bBot = MezclaColorMenu(SColor(190, 18, 24, 38), SColor(250, 204, 148, 42), he);
			const SColor bBdr = MezclaColorMenu(SColor(115, 146, 166, 204), SColor(255, 255, 238, 172), he);
			if(!PillSDF(bx0, by0, bx1, by1, bTop, bBot, bBdr, 7.f * s, std::max(1.f, s), 0.45f + 0.30f * he, aItem))
				RectV(bx0, by0, bx1, by1, bTop, bBot);
			if(fMini) {
				const SColor numCol = he > 0.45f
					? SColor((irr::u32)(255 * aItem), 24, 18, 8)
					: SColor((irr::u32)(235 * aItem), 214, 224, 244);
				Texto(fMini, std::to_wstring(i + 1), irr::core::recti((int)bx0, (int)by0, (int)bx1, (int)by1), numCol, true, &OPT.list_rect);
			}
		}

		// Texto multilinea completo del efecto
		if(fBody) {
			float ty = iy0 + (it.h - (float)it.lineas.size() * lh) * 0.5f;
			const SColor txtCol = MezclaColorMenu(
				SColor((irr::u32)(242 * aItem), 232, 236, 246),
				SColor((irr::u32)(255 * aItem), 255, 248, 226),
				he);
			for(const auto& l : it.lineas) {
				if(ty + lh >= listY0 && ty <= listY1) {
					const irr::core::recti rl((int)(listX0 + 13.f * s + badgeColW), (int)ty, (int)(listX1 - rightPadItem), (int)(ty + lh));
					Texto(fBody, l, rl, txtCol, false, &OPT.list_rect);
				}
				ty += lh;
			}
		}

		// Flecha sutil a la derecha en la opcion enfocada
		if(fMini && he > 0.05f && cyCard >= listY0 + 6.f && cyCard <= listY1 - 6.f) {
			const irr::core::recti ra((int)(listX1 - 24.f * s + 3.f * s * he), (int)(cyCard - 10.f * s), (int)(listX1 - 6.f * s + 3.f * s * he), (int)(cyCard + 10.f * s));
			Texto(fMini, L"→", ra, SColor((irr::u32)(240 * he * aItem), 248, 214, 108), true, &OPT.list_rect);
		}
	}

	// Scrollbar arrastrable si hay muchas opciones
	if(OPT.max_scroll > 0.f) {
		const float sx = x1 - padX - 4.f * s;
		const float padSB = std::max(6.f, 7.f * s);
		OPT.scroll_track = irr::core::recti((int)(sx - padSB), (int)listY0, (int)(sx + padSB), (int)listY1);
		const bool sbHov = OPT.dragging_scroll || OPT.scroll_track.isPointInside(raton);
		const float halfW = sbHov ? std::max(2.5f, 2.5f * s) : std::max(1.5f, 1.5f * s);
		const float th = listY1 - listY0;
		const float thumbH = std::max(24.f * s, th * (listH / std::max(1.f, totalH)));
		const float thumbY = listY0 + (th - thumbH) * (OPT.scroll / OPT.max_scroll);
		RectV(sx - halfW, listY0, sx + halfW, listY1, SColor((irr::u32)((sbHov ? 95 : 60) * a), 185, 195, 215), SColor((irr::u32)((sbHov ? 95 : 60) * a), 185, 195, 215));
		RectV(sx - halfW, thumbY, sx + halfW, thumbY + thumbH,
			  sbHov ? SColor((irr::u32)(245 * a), 248, 212, 104) : SColor((irr::u32)(220 * a), 232, 192, 92),
			  sbHov ? SColor((irr::u32)(245 * a), 214, 166, 56) : SColor((irr::u32)(220 * a), 192, 148, 52));
	} else {
		OPT.scroll_track = irr::core::recti();
		OPT.dragging_scroll = false;
	}

	// 5) Pie con atajos de teclado y boton Cancelar (solo si la seleccion es cancelable)
	const float footY0 = y1 - footerH;
	RectH(x0 + padX, footY0, x1 - padX, footY0 + 1.f, SColor((irr::u32)(85 * a), 165, 182, 216), SColor((irr::u32)(25 * a), 165, 182, 216));

	const bool canCancel = OpcionesCancelables();
	float hintRight = x1 - padX;
	if(canCancel) {
		const std::wstring cLbl = Tr(L"Cancel  [Esc]", L"Cancelar  [Esc]");
		const float cw = fMini ? std::max(108.f * s, (float)AnchoTexto(fMini, cLbl) + 24.f * s) : 114.f * s;
		const float cx1 = x1 - padX, cx0 = cx1 - cw;
		const float cy0 = footY0 + 8.f * s, cy1 = y1 - 8.f * s;
		OPT.cancel_rect = irr::core::recti((int)cx0, (int)cy0, (int)cx1, (int)cy1);
		const bool hovC = OPT.cancel_rect.isPointInside(raton);
		const SColor topC = hovC ? SColor(220, 152, 44, 56) : SColor(150, 36, 40, 56);
		const SColor botC = hovC ? SColor(235, 104, 28, 38) : SColor(175, 22, 26, 38);
		const SColor bdrC = hovC ? SColor(245, 246, 122, 134) : SColor(125, 160, 174, 206);
		if(!PillSDF(cx0, cy0, cx1, cy1, topC, botC, bdrC, 8.f * s, std::max(1.f, s), 0.40f + 0.25f * (hovC ? 1.f : 0.f), a))
			RectV(cx0, cy0, cx1, cy1, topC, botC);
		if(fMini)
			Texto(fMini, cLbl, OPT.cancel_rect, hovC ? SColor((irr::u32)(255 * a), 255, 242, 244) : SColor((irr::u32)(230 * a), 214, 220, 236), true);
		hintRight = cx0 - 10.f * s;
	} else {
		OPT.cancel_rect = irr::core::recti();
	}

	if(fMini) {
		const std::wstring hint = Tr(L"Click or press 1–9 · ↑↓ + Enter", L"Clic o teclas 1–9 · ↑↓ + Enter");
		const irr::core::recti rh((int)(x0 + padX), (int)(footY0 + 4.f * s), (int)hintRight, (int)(y1 - 4.f * s));
		Texto(fMini, hint, rh, SColor((irr::u32)(175 * a), 168, 182, 212), false, &rh);
	}
}

bool ClicOpciones(const irr::SEvent& ev) {
	if(!OPT.activo || !mainGame || EstaCerrando(mainGame->wOptions))
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);

	auto AplicarDragOpt = [&](int my) {
		if(OPT.max_scroll <= 0.f) return;
		const float sy0 = (float)OPT.scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)OPT.scroll_track.getHeight());
		const float total = OPT.view_h + OPT.max_scroll;
		const float thumbH = std::max(24.f, th * (OPT.view_h / std::max(1.f, total)));
		const float usable = std::max(1.f, th - thumbH);
		const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - thumbH * 0.5f) / usable));
		OPT.scroll = OPT.scroll_obj = frac * OPT.max_scroll;
	};

	if(OPT.dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			OPT.dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			AplicarDragOpt(p.Y);
			return true;
		}
	}

	if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
		if(OPT.max_scroll > 0.f && OPT.modal_rect.isPointInside(p)) {
			const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
			OPT.scroll_obj = std::max(0.f, std::min(OPT.scroll_obj - d * 48.f, OPT.max_scroll));
			return true;
		}
		return true; // bloquear rueda al tablero mientras wOptions esta abierto
	}

	int hit = -1;
	for(size_t i = 0; i < OPT.items.size(); ++i) {
		if(OPT.items[i].rect.getHeight() > 0 && OPT.items[i].rect.isPointInside(p)) {
			hit = (int)i;
			break;
		}
	}
	const bool hitCancel = OpcionesCancelables() && OPT.cancel_rect.getWidth() > 0 && OPT.cancel_rect.isPointInside(p);

	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(OPT.max_scroll > 0.f && OPT.scroll_track.isPointInside(p)) {
			OPT.dragging_scroll = true;
			AplicarDragOpt(p.Y);
			return true;
		}
		OPT.pressed = hit;
		OPT.cancelPressed = hitCancel;
		return true;
	case irr::EMIE_LMOUSE_LEFT_UP: {
		const int a = OPT.pressed;
		const bool c = OPT.cancelPressed;
		OPT.pressed = -1;
		OPT.cancelPressed = false;
		if(c && hitCancel) {
			CancelarOpciones();
			return true;
		}
		if(a >= 0 && a == hit) {
			ConfirmarOpcion((size_t)a);
			return true;
		}
		return true;
	}
	case irr::EMIE_RMOUSE_LEFT_UP:
		if(OpcionesCancelables())
			CancelarOpciones();
		return true;
	default:
		return true; // modal: ningun clic pasa al tablero debajo
	}
}

bool TeclaOpciones(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!OPT.activo || !g || EstaCerrando(g->wOptions))
		return false;
	const size_t n = g->dField.select_options.size();
	if(n == 0)
		return false;
	// Pequeno margen al abrir para evitar confirmar con la tecla que abrio el prompt
	if(OPT.t < 0.22f)
		return true;

	const auto k = ev.KeyInput.Key;
	if(k == irr::KEY_ESCAPE) {
		if(OpcionesCancelables())
			CancelarOpciones();
		return true;
	}
	if(k == irr::KEY_UP || k == irr::KEY_KEY_W) {
		OPT.focus = (OPT.focus + (int)n - 1) % (int)n;
		AsegurarFocoVisibleOpciones();
		return true;
	}
	if(k == irr::KEY_DOWN || k == irr::KEY_KEY_S) {
		OPT.focus = (OPT.focus + 1) % (int)n;
		AsegurarFocoVisibleOpciones();
		return true;
	}
	if(k == irr::KEY_RETURN || k == irr::KEY_SPACE) {
		const size_t idx = (OPT.focus >= 0 && OPT.focus < (int)n) ? (size_t)OPT.focus : 0u;
		ConfirmarOpcion(idx);
		return true;
	}
	if(k >= irr::KEY_KEY_1 && k <= irr::KEY_KEY_9) {
		const size_t idx = (size_t)(k - irr::KEY_KEY_1);
		if(idx < n)
			ConfirmarOpcion(idx);
		return true;
	}
	if(k >= irr::KEY_NUMPAD1 && k <= irr::KEY_NUMPAD9) {
		const size_t idx = (size_t)(k - irr::KEY_NUMPAD1);
		if(idx < n)
			ConfirmarOpcion(idx);
		return true;
	}
	return false;
}
struct CancelBarUI {
	bool visible = false;
	bool esFinish = false;
	float anim_a = 0.f;
	float hover_a = 0.f;
	bool pressed = false;
	irr::core::recti rect;
} CB;

void DibujarBotonCancelarTerminar(float dt, float s) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building || !g->btnCancelOrFinish) {
		CB.visible = false;
		CB.anim_a = 0.f;
		CB.pressed = false;
		return;
	}
	OcultarOriginal(g->btnCancelOrFinish);

	const bool bloquear = pregunta_activa || OPT.activo || IsFileSaveOpen() || IsSettingsOpen() ||
						  (g->wMessage && g->wMessage->isVisible()) ||
						  (g->wPosSelect && g->wPosSelect->isVisible());
	const bool show = g->btnCancelOrFinish->isVisible() && !bloquear;
	CB.visible = show;
	CB.anim_a = clamp01(CB.anim_a + (show ? dt / 150.f : -dt / 120.f));
	if(CB.anim_a < 0.01f) {
		CB.hover_a = 0.f;
		CB.pressed = false;
		return;
	}

	const wchar_t* rawTxt = g->btnCancelOrFinish->getText();
	CB.esFinish = rawTxt && (std::wstring(rawTxt) == gDataManager->GetSysString(1296));
	const bool esCadena = (g->dInfo.curMsg == MSG_SELECT_CHAIN);

	const std::wstring mainLbl = CB.esFinish
		? Tr(L"Finish Selection", L"Terminar selección")
		: (esCadena ? Tr(L"Don't Chain", L"No encadenar") : Tr(L"Cancel", L"Cancelar"));
	const std::wstring keyLbl = L"Esc";

	auto* fMain = fPan ? fPan : fMini;
	auto* fKey = fMini ? fMini : fMain;
	if(!fMain)
		return;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const auto raton = g->device->getCursorControl()->getPosition();

	const float a = easeOutCubic(CB.anim_a);
	const float mainW = (float)AnchoTexto(fMain, mainLbl);
	const float keyW = (float)AnchoTexto(fKey, keyLbl) + 14.f * s;
	const float iconW = 16.f * s;
	const float btnW = std::max(168.f * s, iconW + mainW + keyW + 40.f * s);
	const float btnH = 34.f * s;

	// Posicion abajo-centro justo encima de la mano del jugador
	const float cx = W * 0.5f;
	const float cy = H * 0.778f + (1.f - a) * 10.f * s;
	const float x0 = cx - btnW * 0.5f, y0 = cy - btnH * 0.5f;
	const float x1 = cx + btnW * 0.5f, y1 = cy + btnH * 0.5f;
	CB.rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);

	const bool hov = show && CB.rect.isPointInside(raton);
	CB.hover_a = clamp01(CB.hover_a + (hov ? dt / 70.f : -dt / 120.f));
	const float hv = easeOutCubic(CB.hover_a);
	const float pulse = 0.65f + 0.35f * std::sin(TiempoSegundos() * 3.4f);
	const float pressOff = (CB.pressed && hov) ? (1.5f * s) : 0.f;

	const SColor accent = CB.esFinish ? SColor(255, 84, 214, 156) : SColor(255, 244, 92, 104);
	const SColor bgTop = CB.esFinish
		? SColor((irr::u32)((188 + 42 * hv) * a), (irr::u32)(18 + 20 * hv), (irr::u32)(58 + 38 * hv), (irr::u32)(46 + 24 * hv))
		: SColor((irr::u32)((190 + 42 * hv) * a), (irr::u32)(68 + 44 * hv), (irr::u32)(18 + 14 * hv), (irr::u32)(26 + 16 * hv));
	const SColor bgBot = CB.esFinish
		? SColor((irr::u32)((216 + 30 * hv) * a), (irr::u32)(10 + 12 * hv), (irr::u32)(36 + 22 * hv), (irr::u32)(28 + 14 * hv))
		: SColor((irr::u32)((218 + 28 * hv) * a), (irr::u32)(40 + 26 * hv), (irr::u32)(10 + 8 * hv), (irr::u32)(16 + 10 * hv));
	const SColor bdrCol = SColor((irr::u32)((190 + 55 * std::max(hv, pulse * 0.55f)) * a), accent.getRed(), accent.getGreen(), accent.getBlue());

	// Halo luminoso sutil para que destaque sobre el tablero
	Brillo({ cx, cy + pressOff }, btnW * (0.72f + 0.12f * hv), escala(accent, (0.20f * pulse + 0.22f * hv) * a));

	if(!PanelVidrio(x0, y0 + pressOff, x1, y1 + pressOff, bgTop, bgBot, bdrCol, 16.f, a, 0.92f)) {
		RectV(x0, y0 + pressOff, x1, y1 + pressOff, bgTop, bgBot);
		Contorno(x0, y0 + pressOff, x1 - 1, y1 + pressOff - 1, 1, bdrCol);
	}

	// Icono semantico a la izquierda (51 = Si/Terminar, 52 = No/Cancelar)
	const float icoX = x0 + 20.f * s;
	IconoAtlas(CB.esFinish ? 51 : 52, icoX, cy + pressOff, 14.f * s,
			   SColor((irr::u32)(255 * a), std::min(255u, accent.getRed() + 30u), std::min(255u, accent.getGreen() + 30u), std::min(255u, accent.getBlue() + 30u)));

	// Texto principal
	const float keyX1 = x1 - 10.f * s;
	const float keyX0 = keyX1 - keyW;
	Texto(fMain, mainLbl,
		  irr::core::recti((int)(icoX + 12.f * s), (int)(y0 + pressOff), (int)(keyX0 - 6.f * s), (int)(y1 + pressOff)),
		  SColor((irr::u32)(255 * a), 252, 248, 250), true);

	// Micro-chip [Esc] a la derecha
	const float ky0 = cy - 9.5f * s + pressOff, ky1 = cy + 9.5f * s + pressOff;
	if(!PillSDF(keyX0, ky0, keyX1, ky1, SColor(145, 16, 18, 28), SColor(175, 10, 12, 20),
				SColor(150, accent.getRed(), accent.getGreen(), accent.getBlue()), 6.f * s, std::max(1.f, s), 0.25f, a))
		RectV(keyX0, ky0, keyX1, ky1, SColor((irr::u32)(155 * a), 16, 18, 28), SColor((irr::u32)(175 * a), 10, 12, 20));
	Texto(fKey, keyLbl, irr::core::recti((int)keyX0, (int)ky0, (int)keyX1, (int)ky1),
		  SColor((irr::u32)(235 * a), 240, 232, 236), true);
}

// ---------------------------------------------------------------------------
// Modal Glassmorphism de Guardar Repeticion / Archivo (wFileSave)
struct FileSaveUI {
	bool was_visible = false;
	float open_a = 0.f;
	std::wstring text;
	size_t caret = 0;
	bool select_all = false;
	float caret_t = 0.f;
	irr::core::recti modal_rect;
	irr::core::recti input_rect;
	irr::core::recti save_rect;
	irr::core::recti cancel_rect;
	irr::core::recti close_rect;
} FS;

bool VentanaFileSaveActiva() {
	auto g = mainGame;
	return g && g->wFileSave && g->wFileSave->isVisible() && !EstaCerrando(g->wFileSave);
}

void LimpiarFadeFileSave() {
	auto g = mainGame;
	if(!g || !g->wFileSave)
		return;
	for(auto it = g->fadingList.begin(); it != g->fadingList.end();) {
		if(it->guiFading == g->wFileSave)
			it = g->fadingList.erase(it);
		else
			++it;
	}
	RestaurarOriginal(g->wFileSave);
}

void ConfirmarFileSave() {
	auto g = mainGame;
	if(!g || !g->wFileSave || !g->ebFileSaveName || !g->btnFileSaveYes)
		return;
	size_t ini = 0, fin = FS.text.size();
	while(ini < fin && (FS.text[ini] == L' ' || FS.text[ini] == L'\t')) ++ini;
	while(fin > ini && (FS.text[fin - 1] == L' ' || FS.text[fin - 1] == L'\t')) --fin;
	if(fin <= ini)
		return;
	const std::wstring clean = FS.text.substr(ini, fin - ini);
	g->ebFileSaveName->setText(clean.c_str());
	LimpiarFadeFileSave();
	GUIUtils::ClickButton(g->device, g->btnFileSaveYes);
}

void CancelarFileSave() {
	auto g = mainGame;
	if(!g || !g->wFileSave || !g->btnFileSaveNo)
		return;
	LimpiarFadeFileSave();
	GUIUtils::ClickButton(g->device, g->btnFileSaveNo);
}

bool EsCaracterNombreValido(wchar_t ch) {
	if(ch < 0x20 || ch == 0x7f)
		return false;
	switch(ch) {
	case L'/': case L'\\': case L':': case L'*':
	case L'?': case L'"':  case L'<': case L'>': case L'|':
		return false;
	default:
		return true;
	}
}
} // namespace

void DibujarMenus() {
	auto g = mainGame;
	if(!g->dInfo.isInDuel) {
		menu_activo = pregunta_activa = OPT.activo = false;
		CB.visible = false;
		CB.anim_a = 0.f;
		return;
	}
	FuentesHUD();
	FuentesPanel();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const float s = (float)g->driver->getScreenSize().Height / 640.f;
	const auto raton = g->device->getCursorControl()->getPosition();
	// ventanas de escoger, buscar y anunciar: siempre en el centro de la pantalla (wOptions usa nuestro modal propio)
	{
		const auto sz = g->driver->getScreenSize();
		for(irr::gui::IGUIElement* w : { (irr::gui::IGUIElement*)g->wHand, (irr::gui::IGUIElement*)g->wFTSelect, (irr::gui::IGUIElement*)g->wMessage,
				(irr::gui::IGUIElement*)g->wPosSelect, (irr::gui::IGUIElement*)g->wCardSelect,
				(irr::gui::IGUIElement*)g->wCardDisplay, (irr::gui::IGUIElement*)g->wANNumber, (irr::gui::IGUIElement*)g->wANCard,
				(irr::gui::IGUIElement*)g->wANAttribute, (irr::gui::IGUIElement*)g->wANRace }) {
			if(!w || !w->isVisible())
				continue;
			const auto r = w->getRelativePosition();
			if(r.UpperLeftCorner.X < -5000)
				continue;
			const irr::s32 x0 = ((irr::s32)sz.Width - r.getWidth()) / 2, y0 = ((irr::s32)sz.Height - r.getHeight()) / 2;
			if(r.UpperLeftCorner.X != x0 || r.UpperLeftCorner.Y != y0)
				w->setRelativePosition(irr::core::vector2di(x0, y0));
		}
	}
	// Mantener wOptions fuera de pantalla siempre durante el duelo para que el cuadro gris legacy nunca parpadee
	OcultarVentanaConFade(g->wOptions);
	// la pregunta y el selector de opciones tienen prioridad sobre el menu flotante de la carta
	irr::core::recti tmp;
	EsconderGuardando(g->wQuery, tmp);
	EsconderGuardando(g->wCmdMenu, menu_rect);
	static bool antes_q = false, antes_m = false, antes_o = false;
	static int ult_hover_menu = -1;
	const bool vq = g->wQuery && g->wQuery->isVisible() && !EstaCerrando(g->wQuery);
	const bool vo = g->wOptions && g->wOptions->isVisible() && !EstaCerrando(g->wOptions) && !g->dField.select_options.empty();
	const bool vm = g->wCmdMenu && g->wCmdMenu->isVisible();
	if(vq && !antes_q) {
		pregunta_t = 0;
		SonidoUltra("chain_prompt", 120.f);
	}
	if(vo && !antes_o) {
		OPT.t = 0.f;
		OPT.focus = 0;
		OPT.pressed = -1;
		OPT.cancelPressed = false;
		OPT.scroll = OPT.scroll_obj = 0.f;
		OPT.dragging_scroll = false;
		OPT.hover.assign(g->dField.select_options.size(), 0.f);
		SonidoUltra("chain_prompt", 120.f);
	}
	if(vm && !antes_m) {
		menu_t = 0;
		ult_hover_menu = -1;
		for(float& h : menu_hover) h = 0.f;
		SonidoUltra("menu_open", 80.f);
	}
	if(!vm && !vq)
		ult_hover_menu = -1;
	antes_q = vq;
	antes_o = vo;
	antes_m = vm;
	pregunta_activa = vq;
	OPT.activo = !pregunta_activa && vo;
	menu_activo = !pregunta_activa && !OPT.activo && vm;

	if(pregunta_activa) {
		ArmarPregunta(s);
		DibujarPregunta(dt, s);
	} else if(OPT.activo) {
		menu_botones.clear();
		menu_apretado = -1;
		DibujarOpciones(dt, s);
		return;
	} else if(menu_activo) {
		ArmarMenuCarta(s);
		menu_t = std::min(1.f, menu_t + dt / 190.f);
	} else {
		menu_botones.clear();
		menu_apretado = -1;
		DibujarBotonCancelarTerminar(dt, s);
		return;
	}

	int hoveredIdx = -1;
	for(size_t i = 0; i < menu_botones.size(); ++i) {
		const auto& b = menu_botones[i];
		const bool encima = b.hitbox.isPointInside(raton);
		float& h = menu_hover[std::min<size_t>(i, 11)];
		h = clamp01(h + (encima ? dt / 75.f : -dt / 120.f));
		if(encima)
			hoveredIdx = (int)i;
		float k = 1.f, alfa = 1.f;
		if(menu_activo) {
			const float ki = clamp01((menu_t * 190.f - i * 28.f) / 140.f);
			k = EaseOutBack(ki);
			alfa = ki;
		} else {
			alfa = easeOutCubic(pregunta_t);
		}
		BotonAccionMenu(b, k, easeOutCubic(h), menu_apretado == (int)i && encima, alfa, s);
	}

	// Tooltip inteligente Glassmorphism sobre el boton de accion en hover
	if(hoveredIdx != ult_hover_menu) {
		if(hoveredIdx >= 0)
			SonidoUltra("ui_hover", 45.f);
		ult_hover_menu = hoveredIdx;
	}
	if(menu_activo && hoveredIdx >= 0 && hoveredIdx < (int)menu_botones.size()) {
		const float hAlfa = easeOutCubic(menu_hover[std::min<size_t>((size_t)hoveredIdx, 11)]);
		DibujarTooltipAccion(menu_botones[hoveredIdx], hAlfa, s);
	}

	DibujarBotonCancelarTerminar(dt, s);
}

bool ClicMenus(const irr::SEvent& ev) {
	if(OPT.activo)
		return ClicOpciones(ev);

	// Boton destacado Cancelar / Terminar abajo-centro
	if(CB.visible && ev.EventType == irr::EET_MOUSE_INPUT_EVENT) {
		const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
		const bool insideCB = CB.rect.isPointInside(p);
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN && insideCB) {
			CB.pressed = true;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP && CB.pressed) {
			CB.pressed = false;
			if(insideCB && mainGame) {
				if(!SonidoUltra(CB.esFinish ? "ui_confirm" : "ui_cancel", 55.f))
					SonidoMomento("boton_raton");
				mainGame->dField.CancelOrFinish();
			}
			return true;
		}
		if(insideCB && (ev.MouseInput.Event == irr::EMIE_LMOUSE_DOUBLE_CLICK || ev.MouseInput.Event == irr::EMIE_RMOUSE_PRESSED_DOWN))
			return true;
	}

	if(menu_botones.empty() || (!menu_activo && !pregunta_activa))
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	int idx = -1;
	for(size_t i = 0; i < menu_botones.size(); ++i) {
		if(menu_botones[i].hitbox.isPointInside(p))
			idx = (int)i;
	}
	// con la pregunta abierta, ningun clic pasa al tablero
	const bool tapa = pregunta_activa && (pregunta_caja.isPointInside(p) || pregunta_carta.isPointInside(p));
	auto AplicarDragPregunta = [&](int my) {
		if(pregunta_max_scroll <= 0.f) return;
		const float sy0 = (float)pregunta_scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)pregunta_scroll_track.getHeight());
		const float h = std::max(20.f, th * pregunta_view_h / std::max(1.f, pregunta_view_h + pregunta_max_scroll));
		const float usable = std::max(1.f, th - h);
		const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - h * 0.5f) / usable));
		pregunta_scroll = pregunta_scroll_obj = frac * pregunta_max_scroll;
	};
	if(pregunta_dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			pregunta_dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			AplicarDragPregunta(p.Y);
			return true;
		}
	}
	if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL && pregunta_activa && pregunta_carta.isPointInside(p)) {
		const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
		const float maxStep = pregunta_view_h > 20.f ? pregunta_view_h * 0.45f : pregunta_line_h * 4.f;
		const float paso = std::min(pregunta_line_h * 2.2f, maxStep);
		pregunta_scroll_obj = std::max(0.f, std::min(pregunta_scroll_obj - d * paso, pregunta_max_scroll));
		return true;
	}
	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(pregunta_activa && pregunta_max_scroll > 0.f && pregunta_scroll_track.isPointInside(p)) {
			pregunta_dragging_scroll = true;
			AplicarDragPregunta(p.Y);
			return true;
		}
		if(idx < 0)
			return tapa;
		menu_apretado = idx;
		return true;
	case irr::EMIE_LMOUSE_LEFT_UP: {
		const int a = menu_apretado;
		menu_apretado = -1;
		if(a < 0)
			return tapa;
		if(a == idx && a < (int)menu_botones.size() && menu_botones[a].bt) {
			if(pregunta_activa) {
				const bool esNoBtn = (menu_botones[a].bt == mainGame->btnNo);
				SonidoUltra(esNoBtn ? "ui_cancel" : "action_select", 45.f);
			} else {
				SonidoUltra("action_select", 45.f);
			}
			irr::SEvent e{};
			e.EventType = irr::EET_GUI_EVENT;
			e.GUIEvent.Caller = menu_botones[a].bt;
			e.GUIEvent.Element = nullptr;
			e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
			mainGame->device->postEventFromUser(e);
		}
		return true;
	}
	default:
		return tapa;
	}
}

bool TeclaMenus(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building || ev.EventType != irr::EET_KEY_INPUT_EVENT)
		return false;
	if(!ev.KeyInput.PressedDown || g->HasFocus(irr::gui::EGUIET_EDIT_BOX))
		return false;

	// Selector de efectos/opciones moderno (wOptions): responde incluso durante fade-in offscreen
	if(OPT.activo)
		return TeclaOpciones(ev);

	if(!g->fadingList.empty())
		return false;

	auto DispararBoton = [&](irr::gui::IGUIButton* bt) -> bool {
		if(!bt || !bt->isEnabled())
			return false;
		irr::SEvent e{};
		e.EventType = irr::EET_GUI_EVENT;
		e.GUIEvent.Caller = bt;
		e.GUIEvent.Element = nullptr;
		e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
		g->device->postEventFromUser(e);
		return true;
	};

	const auto k = ev.KeyInput.Key;
	const bool esSi = (k == irr::KEY_SPACE || k == irr::KEY_RETURN);
	const bool esNo = (k == irr::KEY_BACK || k == irr::KEY_DELETE || k == irr::KEY_ESCAPE);

	// 1. Dialogo de reaccion / pregunta Si/No (wQuery)
	if(pregunta_activa && g->wQuery && g->wQuery->isVisible()) {
		if(esSi || esNo) {
			// Pequeno margen de 55ms al abrir para evitar disparar dos prompts seguidos por accidente
			if(pregunta_t < 0.30f)
				return true;
			SonidoUltra(esSi ? "action_select" : "ui_cancel", 45.f);
			return DispararBoton(esSi ? g->btnYes : g->btnNo);
		}
		return false;
	}

	// 2. Mensaje de aviso en duelo (wMessage)
	if(g->wMessage && g->wMessage->isVisible() && g->btnMsgOK) {
		if(esSi || k == irr::KEY_ESCAPE) {
			SonidoUltra(k == irr::KEY_ESCAPE ? "ui_cancel" : "action_select", 45.f);
			return DispararBoton(g->btnMsgOK);
		}
		return false;
	}

	// 3. Cancelar / Terminar cuando el boton Cancelar/Terminar esta activo (cadenas, objetivos, tributos, etc.)
	if(esNo && g->btnCancelOrFinish && g->btnCancelOrFinish->isVisible() &&
	   !LogAbierto() && !AjustesAbierto() && !IsSettingsOpen() && !IsFileSaveOpen()) {
		if(!SonidoUltra("ui_cancel", 55.f))
			SonidoMomento("boton_raton");
		g->dField.CancelOrFinish();
		return true;
	}

	return false;
}

// ============================================================================
// API publica del Modal Glassmorphism de Guardar Repeticion / Archivo (wFileSave)
// ============================================================================
bool IsFileSaveOpen() {
	return VentanaFileSaveActiva();
}

void PrepareFileSaveModal() {
	if(VentanaFileSaveActiva())
		OcultarVentanaConFade(mainGame->wFileSave);
}

void DrawFileSaveModal() {
	auto g = mainGame;
	if(!g || !g->driver)
		return;
	const bool open = VentanaFileSaveActiva();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);

	if(open) {
		OcultarVentanaConFade(g->wFileSave);
		if(!FS.was_visible) {
			FS.was_visible = true;
			const wchar_t* cur = (g->ebFileSaveName && g->ebFileSaveName->getText()) ? g->ebFileSaveName->getText() : L"";
			FS.text = cur;
			FS.caret = FS.text.size();
			FS.select_all = !FS.text.empty();
			FS.caret_t = 0.f;
		}
		FS.open_a = clamp01(FS.open_a + dt / 155.f);
	} else {
		if(FS.was_visible) {
			FS.was_visible = false;
			RestaurarOriginal(g->wFileSave);
		}
		FS.open_a = clamp01(FS.open_a - dt / 120.f);
		if(FS.open_a < 0.01f)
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
	const float a = easeOutCubic(FS.open_a);
	const auto raton = g->device->getCursorControl()->getPosition();
	FS.caret_t += dt / 1000.f;

	// Velo oscuro
	RectV(0, 0, W, H, SColor((irr::u32)(156 * a), 4, 6, 12), SColor((irr::u32)(188 * a), 2, 4, 9));

	// Contenedor Glassmorphism centrado (440x226 en base 1024x640)
	irr::core::recti R = g->Resize(292, 204, 732, 430);
	R += irr::core::vector2di(0, (int)((1.f - a) * 14.f * s));
	FS.modal_rect = R;
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;

	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(205, 14, 18, 32), SColor(235, 8, 11, 22), SColor((irr::u32)(220 * a), 240, 196, 82), 14.f, a, 0.96f)) {
		RectV(X0, Y0, X1, Y1, SColor((irr::u32)(244 * a), 14, 18, 32), SColor((irr::u32)(250 * a), 8, 11, 22));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor((irr::u32)(220 * a), 240, 196, 82));
	}

	// Cabecera con icono de repeticion + titulo + boton cerrar
	const bool esGuardarRep = g->dInfo.isInDuel || (g->wFileSave && g->wFileSave->getText() && std::wstring(g->wFileSave->getText()) == gDataManager->GetSysString(1340));
	const std::wstring titleStr = esGuardarRep
		? std::wstring(Tr(L"Save Replay", L"Guardar repetición"))
		: ((g->wFileSave && g->wFileSave->getText() && g->wFileSave->getText()[0]) ? std::wstring(g->wFileSave->getText()) : std::wstring(Tr(L"Save File", L"Guardar archivo")));

	IconoAtlas(57, X0 + 28.f * s, Y0 + 30.f * s, 20.f * s, SColor((irr::u32)(250 * a), 246, 206, 92));
	Texto(fBig, titleStr,
		  irr::core::recti((int)(X0 + 46.f * s), (int)(Y0 + 14.f * s), (int)(X1 - 46.f * s), (int)(Y0 + 46.f * s)),
		  SColor((irr::u32)(252 * a), 250, 246, 232), false, &R);

	FS.close_rect = irr::core::recti((int)(X1 - 40.f * s), (int)(Y0 + 16.f * s), (int)(X1 - 14.f * s), (int)(Y0 + 42.f * s));
	const bool hovClose = FS.close_rect.isPointInside(raton);
	if(!PillSDF((float)FS.close_rect.UpperLeftCorner.X, (float)FS.close_rect.UpperLeftCorner.Y,
				(float)FS.close_rect.LowerRightCorner.X, (float)FS.close_rect.LowerRightCorner.Y,
				hovClose ? SColor(205, 206, 66, 80) : SColor(115, 30, 36, 54),
				hovClose ? SColor(220, 152, 40, 52) : SColor(135, 18, 23, 36),
				hovClose ? SColor(240, 252, 134, 146) : SColor(95, 142, 160, 194), 8.f * s, std::max(1.f, s), 0.35f, a))
		RectV((float)FS.close_rect.UpperLeftCorner.X, (float)FS.close_rect.UpperLeftCorner.Y,
			  (float)FS.close_rect.LowerRightCorner.X, (float)FS.close_rect.LowerRightCorner.Y, SColor(145, 30, 36, 54), SColor(165, 18, 23, 36));
	IconoAtlas(52, (float)FS.close_rect.getCenter().X, (float)FS.close_rect.getCenter().Y, 11.f * s, SColor((irr::u32)((hovClose ? 255 : 220) * a), 244, 246, 252));

	RectH(X0 + 18.f * s, Y0 + 54.f * s, X1 - 18.f * s, Y0 + 55.f * s, SColor((irr::u32)(115 * a), 240, 196, 82), SColor((irr::u32)(16 * a), 240, 196, 82));

	// Etiqueta descriptiva
	const std::wstring hintStr = esGuardarRep
		? std::wstring(Tr(L"Enter a name for this duel replay:", L"Escribe un nombre para la repetición del duelo:"))
		: ((g->stFileSaveHint && g->stFileSaveHint->getText() && g->stFileSaveHint->getText()[0]) ? std::wstring(g->stFileSaveHint->getText()) : std::wstring(Tr(L"Enter file name:", L"Escribe el nombre del archivo:")));
	Texto(fBody, hintStr,
		  irr::core::recti((int)(X0 + 22.f * s), (int)(Y0 + 68.f * s), (int)(X1 - 22.f * s), (int)(Y0 + 88.f * s)),
		  SColor((irr::u32)(215 * a), 198, 210, 234), false, &R);

	// Caja de texto Glassmorphism con cursor parpadeante y seleccion
	const float ix0 = X0 + 22.f * s, ix1 = X1 - 22.f * s;
	const float iy0 = Y0 + 94.f * s, iy1 = Y0 + 132.f * s;
	FS.input_rect = irr::core::recti((int)ix0, (int)iy0, (int)ix1, (int)iy1);
	if(!PillSDF(ix0, iy0, ix1, iy1, SColor(220, 20, 25, 42), SColor(238, 12, 16, 28), SColor(240, 244, 200, 84), 9.f * s, std::max(1.2f, 1.3f * s), 0.45f, a)) {
		RectV(ix0, iy0, ix1, iy1, SColor(230, 20, 25, 42), SColor(242, 12, 16, 28));
		Contorno(ix0, iy0, ix1 - 1, iy1 - 1, 1, SColor(240, 244, 200, 84));
	}

	const float extBadgeW = esGuardarRep ? 50.f * s : 0.f;
	const irr::core::recti textClip((int)(ix0 + 12.f * s), (int)iy0, (int)(ix1 - 12.f * s - extBadgeW), (int)iy1);
	if(esGuardarRep) {
		Texto(fBody, L".yrp", irr::core::recti((int)(ix1 - extBadgeW - 4.f * s), (int)iy0, (int)(ix1 - 10.f * s), (int)iy1),
			  SColor((irr::u32)(140 * a), 166, 180, 208), true, &R);
	}
	if(FS.text.empty()) {
		Texto(fTitle, Tr(L"My Duel Replay...", L"Mi repetición..."), textClip, SColor((irr::u32)(120 * a), 156, 170, 198), false, &textClip);
	} else {
		FS.caret = std::min(FS.caret, FS.text.size());
		const std::wstring pref = FS.text.substr(0, FS.caret);
		const int caretPx = AnchoTexto(fTitle, pref);
		const int availW = std::max(24, textClip.getWidth() - 6);
		const int scrollX = std::max(0, caretPx - availW + (int)(14.f * s));
		if(FS.select_all) {
			const int selW = std::min(availW, AnchoTexto(fTitle, FS.text));
			RectV((float)textClip.UpperLeftCorner.X, iy0 + 7.f * s, (float)(textClip.UpperLeftCorner.X + selW), iy1 - 7.f * s,
				  SColor((irr::u32)(110 * a), 240, 196, 78), SColor((irr::u32)(110 * a), 206, 158, 48));
		}
		const irr::core::recti drawR(textClip.UpperLeftCorner.X - scrollX, textClip.UpperLeftCorner.Y, textClip.LowerRightCorner.X + scrollX + 60, textClip.LowerRightCorner.Y);
		Texto(fTitle, FS.text, drawR, SColor((irr::u32)(255 * a), 248, 250, 255), false, &textClip);
		if(std::fmod(FS.caret_t, 1.f) < 0.56f) {
			const float cx = (float)(textClip.UpperLeftCorner.X + caretPx - scrollX);
			if(cx >= (float)textClip.UpperLeftCorner.X - 1.f && cx <= (float)textClip.LowerRightCorner.X + 1.f)
				RectV(cx, iy0 + 8.f * s, cx + std::max(1.6f, 1.8f * s), iy1 - 8.f * s, SColor(255, 252, 224, 126), SColor(255, 232, 184, 68));
		}
	}

	// Botones inferiores: Cancelar [Esc] y Guardar [Enter]
	bool hasNonSpace = false;
	for(wchar_t c : FS.text) {
		if(c != L' ' && c != L'\t') { hasNonSpace = true; break; }
	}
	const float btnY0 = Y1 - 54.f * s, btnY1 = Y1 - 18.f * s;
	const float gap = 12.f * s;
	const float btnW = (X1 - X0 - 44.f * s - gap) * 0.5f;
	FS.cancel_rect = irr::core::recti((int)(X0 + 22.f * s), (int)btnY0, (int)(X0 + 22.f * s + btnW), (int)btnY1);
	FS.save_rect   = irr::core::recti((int)(X0 + 22.f * s + btnW + gap), (int)btnY0, (int)(X1 - 22.f * s), (int)btnY1);

	const bool hovCan = FS.cancel_rect.isPointInside(raton);
	const bool hovSav = hasNonSpace && FS.save_rect.isPointInside(raton);

	if(!PillSDF((float)FS.cancel_rect.UpperLeftCorner.X, btnY0, (float)FS.cancel_rect.LowerRightCorner.X, btnY1,
				hovCan ? SColor(195, 48, 56, 78) : SColor(145, 24, 30, 46),
				hovCan ? SColor(215, 30, 36, 54) : SColor(168, 15, 19, 32),
				hovCan ? SColor(215, 192, 206, 234) : SColor(95, 134, 152, 186), 9.f * s, std::max(1.f, s), 0.32f, a))
		RectV((float)FS.cancel_rect.UpperLeftCorner.X, btnY0, (float)FS.cancel_rect.LowerRightCorner.X, btnY1, SColor(155, 24, 30, 46), SColor(175, 15, 19, 32));
	Texto(fTitle, Tr(L"Cancel  [Esc]", L"Cancelar  [Esc]"), FS.cancel_rect, SColor((irr::u32)((hovCan ? 255 : 220) * a), 226, 234, 248), true);

	const float savA = hasNonSpace ? a : (a * 0.45f);
	if(!PillSDF((float)FS.save_rect.UpperLeftCorner.X, btnY0, (float)FS.save_rect.LowerRightCorner.X, btnY1,
				hovSav ? SColor(255, 252, 214, 108) : SColor(240, 234, 188, 74),
				hovSav ? SColor(255, 218, 168, 52) : SColor(245, 184, 136, 38),
				SColor(255, 255, 236, 168), 9.f * s, std::max(1.f, s), 0.62f, savA))
		RectV((float)FS.save_rect.UpperLeftCorner.X, btnY0, (float)FS.save_rect.LowerRightCorner.X, btnY1, SColor(240, 234, 188, 74), SColor(245, 184, 136, 38));
	Texto(fTitle, Tr(L"Save  [Enter]", L"Guardar  [Enter]"), FS.save_rect, SColor((irr::u32)(255 * savA), 22, 17, 8), true);
}

bool FileSaveEvent(const irr::SEvent& ev) {
	if(!VentanaFileSaveActiva())
		return false;
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT && ev.EventType != irr::EET_KEY_INPUT_EVENT)
		return false;

	if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
		if(!ev.KeyInput.PressedDown)
			return true;
		FS.caret_t = 0.f;
		const auto k = ev.KeyInput.Key;
		if(k == irr::KEY_ESCAPE) {
			SonidoMomento("boton_raton");
			CancelarFileSave();
			return true;
		}
		if(k == irr::KEY_RETURN) {
			SonidoMomento("boton_raton");
			ConfirmarFileSave();
			return true;
		}
		if(ev.KeyInput.Control && k == irr::KEY_KEY_A) {
			FS.select_all = !FS.text.empty();
			FS.caret = FS.text.size();
			return true;
		}
		if(ev.KeyInput.Control && k == irr::KEY_KEY_V) {
			if(const wchar_t* clip = Utils::OSOperator ? Utils::OSOperator->getTextFromClipboard() : nullptr) {
				if(FS.select_all) { FS.text.clear(); FS.caret = 0; FS.select_all = false; }
				for(; *clip && FS.text.size() < 96; ++clip) {
					if(EsCaracterNombreValido(*clip)) {
						FS.text.insert(FS.text.begin() + (std::ptrdiff_t)FS.caret, *clip);
						++FS.caret;
					}
				}
			}
			return true;
		}
		if(k == irr::KEY_BACK) {
			if(FS.select_all) { FS.text.clear(); FS.caret = 0; FS.select_all = false; }
			else if(FS.caret > 0 && !FS.text.empty()) { FS.text.erase(FS.caret - 1, 1); --FS.caret; }
			return true;
		}
		if(k == irr::KEY_DELETE) {
			if(FS.select_all) { FS.text.clear(); FS.caret = 0; FS.select_all = false; }
			else if(FS.caret < FS.text.size()) { FS.text.erase(FS.caret, 1); }
			return true;
		}
		if(k == irr::KEY_LEFT)  { FS.select_all = false; if(FS.caret > 0) --FS.caret; return true; }
		if(k == irr::KEY_RIGHT) { FS.select_all = false; if(FS.caret < FS.text.size()) ++FS.caret; return true; }
		if(k == irr::KEY_HOME)  { FS.select_all = false; FS.caret = 0; return true; }
		if(k == irr::KEY_END)   { FS.select_all = false; FS.caret = FS.text.size(); return true; }

		const wchar_t ch = ev.KeyInput.Char;
		if(!ev.KeyInput.Control && EsCaracterNombreValido(ch)) {
			if(FS.select_all) { FS.text.clear(); FS.caret = 0; FS.select_all = false; }
			if(FS.text.size() < 96) {
				FS.text.insert(FS.text.begin() + (std::ptrdiff_t)FS.caret, ch);
				++FS.caret;
			}
		}
		return true;
	}

	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		if(FS.save_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			ConfirmarFileSave();
			return true;
		}
		if(FS.cancel_rect.isPointInside(p) || FS.close_rect.isPointInside(p) || !FS.modal_rect.isPointInside(p)) {
			SonidoMomento("boton_raton");
			CancelarFileSave();
			return true;
		}
		if(FS.input_rect.isPointInside(p)) {
			FS.select_all = false;
			FS.caret = FS.text.size();
			FS.caret_t = 0.f;
		}
		return true;
	}
	return true;
}

} // namespace fino
} // namespace ygo

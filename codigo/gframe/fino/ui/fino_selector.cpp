#include "../fino_internal.h"
#if EDOPRO_MACOS
#include "osx_menu.h"
#endif

namespace ygo {
namespace fino {

// EDOPro Fino: ventanas de escoger y de mirar cartas con cartas en 3D y barra de navegacion Glassmorphism.
// Los botones de EDOPro siguen debajo recibiendo los clics; aqui se dibuja el carrusel 3D y la barra moderna.

namespace {
std::unordered_map<const ClientCard*, Holo> sel_holo[2];

irr::video::ITexture* TexCartaLista(const ClientCard* c, bool conti) {
	auto g = mainGame;
	uint32_t code = c->code ? c->code : (conti ? c->chain_code : 0);
	if(code)
		return g->imageManager.GetTextureCard(code, imgType::ART);
	return g->imageManager.tCover[c->controler & 1];
}

void CartaLista3D(int lista, const irr::core::rectf& r, const ClientCard* c, bool conti, float dt, float alfa, bool raton) {
	auto g = mainGame;
	const auto m = g->device->getCursorControl()->getPosition();
	const bool encima = raton && r.isPointInside({ (float)m.X, (float)m.Y });
	const float cx = r.getCenter().X, cy = r.getCenter().Y;
	const float w = r.getWidth(), h = r.getHeight();
	Holo& H = sel_holo[lista][c];
	AvanzarHolo(H, encima, clamp01((m.X - r.UpperLeftCorner.X) / w), clamp01((m.Y - r.UpperLeftCorner.Y) / h), false, 1.04f, dt, 0.35f);
	if(alfa <= 0.01f)
		return;
	const bool escogida = c->is_selected;
	if(escogida)
		Brillo({ cx, cy }, h * 1.3f, escala(SColor(255, 255, 200, 70), 0.6f * alfa));
	else if(encima)
		Brillo({ cx, cy }, h * 1.25f, escala(SColor(255, 130, 175, 255), 0.3f * alfa * (H.lift - 1) / 0.08f));
	const uint32_t code = c->code ? c->code : (conti ? c->chain_code : 0);
	DibujarCarta3D(TexCartaLista(c, conti), H, cx, cy, w, h, code && CartaEspecial(code), alfa, true, (int)(code % 7));
}

// Estado de cada lista: posicion continua (en cartas), objetivo suave, arrastre y feedback visual
struct EstadoLista {
	float vis = 0.f;
	float objetivo = 0.f;
	bool libre = false;
	float idle_ms = 0.f;
	float wheel_accum = 0.f;
	float hwheel_accum = 0.f;
	float wheel_idle_ms = 0.f;
	bool arrastre = false;
	float agarre = 0.f;
	float hover_thumb = 0.f;
	float hover_izq = 0.f;
	float hover_der = 0.f;
	int press_btn = 0; // -1 izq, +1 der, 0 ninguno
	int n = 0;
};
EstadoLista est_lista[2];

irr::gui::IGUIScrollBar* BarraDe(int lista) { return lista ? mainGame->scrDisplayList : mainGame->scrCardList; }
int CuantasDe(int lista) { return (int)(lista ? mainGame->dField.display_cards.size() : mainGame->dField.selectable_cards.size()); }
irr::gui::IGUIElement* VentanaDe(int lista) { return lista ? mainGame->wCardDisplay : mainGame->wCardSelect; }
irr::gui::CGUIImageButton* const* BotonesDe(int lista) { return lista ? mainGame->btnCardDisplay : mainGame->btnCardSelect; }
irr::gui::IGUIButton* BotonOKDe(int lista) { return lista ? mainGame->btnDisplayOK : mainGame->btnSelectOK; }

SColor MezclarColor(SColor a, SColor b, float t) {
	t = clamp01(t);
	auto lerpU = [t](irr::u32 x, irr::u32 y) -> irr::u32 {
		return (irr::u32)std::lround((float)x + ((float)y - (float)x) * t);
	};
	return SColor(lerpU(a.getAlpha(), b.getAlpha()), lerpU(a.getRed(), b.getRed()),
				  lerpU(a.getGreen(), b.getGreen()), lerpU(a.getBlue(), b.getBlue()));
}

std::wstring TextoRangoLista(int lista) {
	const int n = CuantasDe(lista);
	if(n <= 0)
		return L"0 / 0";
	const int maxIdx = std::max(0, n - 5);
	const int first = std::clamp((int)std::lround(est_lista[lista].vis), 0, maxIdx) + 1;
	const int last = std::min(n, first + 4);
	return std::to_wstring(first) + L"-" + std::to_wstring(last) + L" / " + std::to_wstring(n);
}

struct GeoBarra {
	float x0, y0, x1, y1, alto;
	float pad;
	float lx0, lx1; // boton flecha izquierda
	float rx0, rx1; // riel deslizable
	float dx0, dx1; // boton flecha derecha
	float cx0, cx1; // contador "1-5 / 15"
	float pw, px;   // pastilla dorada
};

GeoBarra Geometria(int lista) {
	auto g = mainGame;
	const auto r0 = BotonesDe(lista)[0]->getAbsolutePosition();
	const float paso = (float)g->Scale(125);
	const float cardW = (float)r0.getWidth();
	GeoBarra G{};
	G.x0 = (float)r0.UpperLeftCorner.X;
	G.x1 = G.x0 + paso * 4.f + cardW;
	G.alto = std::max(22.f, (float)g->Scale(26));
	G.y0 = (float)r0.LowerRightCorner.Y + (float)g->Scale(7);
	G.y1 = G.y0 + G.alto;

	// Evitar cualquier solapamiento con el boton OK incluso en escalas atipicas
	if(auto* ok = BotonOKDe(lista)) {
		const float limiteY = (float)ok->getAbsolutePosition().UpperLeftCorner.Y - std::max(3.f, (float)g->Scale(4));
		if(G.y1 > limiteY && limiteY - G.y0 >= 18.f) {
			G.y1 = limiteY;
			G.alto = G.y1 - G.y0;
		}
	}

	G.pad = std::max(3.f, G.alto * 0.14f);
	const float btnW = std::max(G.alto * 1.08f, 24.f);
	const float gap = std::max(5.f, G.alto * 0.24f);

	FuentesPanel();
	const int totalN = std::max(CuantasDe(lista), 6);
	const std::wstring maxRango = std::to_wstring(totalN) + L"-" + std::to_wstring(totalN) + L" / " + std::to_wstring(totalN);
	const float txtW = fMini ? (float)AnchoTexto(fMini, maxRango) : (float)maxRango.size() * (G.alto * 0.34f);
	const float maxBadgeW = (G.x1 - G.x0) * 0.24f;
	const float badgeW = std::clamp(txtW + G.alto * 0.68f, G.alto * 2.55f, std::max(G.alto * 2.55f, maxBadgeW));

	G.cx1 = G.x1 - G.pad;
	G.cx0 = G.cx1 - badgeW;

	G.lx0 = G.x0 + G.pad;
	G.lx1 = G.lx0 + btnW;

	G.dx1 = G.cx0 - gap;
	G.dx0 = G.dx1 - btnW;

	G.rx0 = G.lx1 + gap;
	G.rx1 = std::max(G.rx0 + 24.f, G.dx0 - gap);

	const int n = std::max(CuantasDe(lista), 6);
	const float riel = std::max(1.f, G.rx1 - G.rx0);
	// Pastilla proporcional a las 5 cartas visibles sobre el total
	G.pw = std::clamp(riel * 5.f / (float)n, G.alto * 1.75f, riel * 0.88f);
	const float maxv = (float)std::max(1, CuantasDe(lista) - 5);
	G.px = G.rx0 + (riel - G.pw) * std::clamp(est_lista[lista].vis / maxv, 0.f, 1.f);
	return G;
}

// Mueve la barra interna de EDOPro a la carta 'idx' y notifica para actualizar los 5 botones subyacentes
void PonerIndice(int lista, int idx) {
	auto sb = BarraDe(lista);
	if(!sb)
		return;
	idx = std::clamp(idx, 0, std::max(0, CuantasDe(lista) - 5));
	if(sb->getPos() / 10 == idx)
		return;
	sb->setPos(idx * 10);
	irr::SEvent e{};
	e.EventType = irr::EET_GUI_EVENT;
	e.GUIEvent.Caller = sb;
	e.GUIEvent.Element = nullptr;
	e.GUIEvent.EventType = irr::gui::EGET_SCROLL_BAR_CHANGED;
	mainGame->device->postEventFromUser(e);
}

void AplicarScrollContinuo(int lista, float deltaCartas) {
	auto sb = BarraDe(lista);
	if(!sb || !sb->isTrulyVisible())
		return;
	const int n = CuantasDe(lista);
	if(n <= 5)
		return;
	const float maxv = (float)(n - 5);
	auto& E = est_lista[lista];
	if(!E.libre)
		E.objetivo = E.vis;
	E.objetivo = std::clamp(E.objetivo + deltaCartas, 0.f, maxv);
	E.libre = true;
	E.idle_ms = 0.f;
	PonerIndice(lista, (int)std::lround(E.objetivo));
}

void AplicarPasoDiscreto(int lista, int pasoCartas) {
	auto sb = BarraDe(lista);
	if(!sb || !sb->isTrulyVisible() || pasoCartas == 0)
		return;
	const int n = CuantasDe(lista);
	if(n <= 5)
		return;
	const int maxIdx = n - 5;
	auto& E = est_lista[lista];
	const int baseIdx = E.libre ? (int)std::lround(E.objetivo) : (sb->getPos() / 10);
	const int nextIdx = std::clamp(baseIdx + pasoCartas, 0, maxIdx);
	E.libre = false;
	E.objetivo = (float)nextIdx;
	E.wheel_accum = 0.f;
	PonerIndice(lista, nextIdx);
}

// Dibuja un chevron vectorizado nitido (< o >) usando dos quads diagonales con MSAA 4x
void DibujarChevron(float cx, float cy, float radio, float grosor, float dir, SColor col) {
	const float dx = radio * 0.44f;
	const float tx = -dir * std::max(1.5f, grosor * 1.18f);
	const float ox = cx - tx * 0.5f;
	const float xBack = ox - dir * dx;
	const float xTip = ox + dir * dx;
	const float yTop = cy - radio;
	const float yBot = cy + radio;

	const vector2df arriba[4] = {
		{ xBack + tx, yTop }, { xBack, yTop },
		{ xTip + tx,  cy   }, { xTip,  cy   }
	};
	const vector2df abajo[4] = {
		{ xTip + tx,  cy   }, { xTip,  cy   },
		{ xBack + tx, yBot }, { xBack, yBot }
	};
	Quad(tBlanco, arriba, col, false);
	Quad(tBlanco, abajo, col, false);
}

// Barra de navegacion Glassmorphism: capsula obsidian, botones flecha, riel hundido, pastilla dorada y contador
void BarraLista(int lista, float dt, float alfa) {
	auto sb = BarraDe(lista);
	if(!sb || !sb->isTrulyVisible() || alfa <= 0.01f)
		return;
	const int n = CuantasDe(lista);
	const float maxv = (float)std::max(1, n - 5);
	const auto G = Geometria(lista);
	auto& E = est_lista[lista];

	const float cy = (G.y0 + G.y1) * 0.5f;
	const float alto = G.alto;
	const float kHover = 1.f - std::exp(-dt / 80.f);
	const auto m = mainGame->device->getCursorControl()->getPosition();
	const bool bloqueado = IsSettingsOpen() || IsFileSaveOpen() || InspeccionActiva();
	const bool enBarra = !bloqueado && (float)m.X >= G.x0 && (float)m.X <= G.x1 && (float)m.Y >= G.y0 - 3.f && (float)m.Y <= G.y1 + 3.f;

	const bool canIzq = E.vis > 0.02f;
	const bool canDer = E.vis < maxv - 0.02f;
	const bool hovIzq = enBarra && canIzq && !E.arrastre && (float)m.X >= G.lx0 && (float)m.X <= G.lx1;
	const bool hovDer = enBarra && canDer && !E.arrastre && (float)m.X >= G.dx0 && (float)m.X <= G.dx1;
	const bool hovThumb = E.arrastre || (enBarra && (float)m.X >= G.px - 2.f && (float)m.X <= G.px + G.pw + 2.f);

	E.hover_izq += ((hovIzq ? 1.f : 0.f) - E.hover_izq) * kHover;
	E.hover_der += ((hovDer ? 1.f : 0.f) - E.hover_der) * kHover;
	E.hover_thumb += ((hovThumb ? 1.f : 0.f) - E.hover_thumb) * kHover;

	// 1) Capsula Glassmorphism principal
	const SColor capTop = MezclarColor(SColor(226, 15, 19, 32), SColor(232, 20, 25, 42), E.hover_thumb * 0.35f);
	const SColor capBot = SColor(240, 9, 12, 22);
	const SColor capBorder = MezclarColor(SColor(138, 118, 138, 184), SColor(200, 232, 188, 96), E.hover_thumb * 0.5f);
	if(!PanelVidrio(G.x0, G.y0, G.x1, G.y1, capTop, capBot, capBorder, 13.f, alfa, 0.62f)) {
		RectV(G.x0, G.y0, G.x1, G.y1, escala(capTop, alfa), escala(capBot, alfa));
		Contorno(G.x0, G.y0, G.x1 - 1.f, G.y1 - 1.f, 1.f, escala(capBorder, alfa));
	}

	// 2) Botones flecha izquierda / derecha
	const float by0 = G.y0 + G.pad;
	const float by1 = G.y1 - G.pad;
	const float bh = std::max(10.f, by1 - by0);
	const float btnRad = bh * 0.48f;

	for(int lado = 0; lado < 2; ++lado) {
		const float bx0 = lado ? G.dx0 : G.lx0;
		const float bx1 = lado ? G.dx1 : G.lx1;
		const bool can = lado ? canDer : canIzq;
		const float h = can ? (lado ? E.hover_der : E.hover_izq) : 0.f;
		const bool press = can && (E.press_btn == (lado ? 1 : -1));
		const float boost = press ? 1.f : h;

		SColor bTop, bBot, bRim, cIcon;
		if(!can) {
			bTop = SColor(110, 20, 24, 36);
			bBot = SColor(125, 14, 17, 26);
			bRim = SColor(55, 86, 98, 130);
			cIcon = SColor(95, 132, 144, 170);
		} else {
			bTop = MezclarColor(SColor(185, 28, 34, 52), SColor(228, 102, 78, 34), boost);
			bBot = MezclarColor(SColor(200, 18, 22, 36), SColor(232, 66, 48, 20), boost);
			bRim = MezclarColor(SColor(110, 128, 146, 188), SColor(235, 244, 204, 108), boost);
			cIcon = MezclarColor(SColor(235, 228, 204, 148), SColor(255, 255, 246, 212), boost);
		}
		if(!PillSDF(bx0, by0, bx1, by1, bTop, bBot, bRim, btnRad, 1.f, can ? (0.35f + 0.35f * boost) : 0.1f, alfa)) {
			RectV(bx0, by0, bx1, by1, escala(bTop, alfa), escala(bBot, alfa));
			Contorno(bx0, by0, bx1 - 1.f, by1 - 1.f, 1.f, escala(bRim, alfa));
		}
		if(can && boost > 0.04f)
			Brillo({ (bx0 + bx1) * 0.5f, cy }, bh * 1.35f, escala(SColor(255, 245, 194, 78), 0.24f * boost * alfa));

		DibujarChevron((bx0 + bx1) * 0.5f, cy, bh * 0.28f, std::max(1.8f, bh * 0.115f), lado ? 1.f : -1.f, escala(cIcon, alfa));
	}

	// 3) Riel hundido redondeado
	const float trackH = std::max(7.f, alto * 0.34f);
	const float ty0 = cy - trackH * 0.5f;
	const float ty1 = cy + trackH * 0.5f;
	const SColor trTop(232, 7, 9, 16);
	const SColor trBot(236, 13, 17, 28);
	const SColor trRim(82, 96, 118, 162);
	if(!PillSDF(G.rx0, ty0, G.rx1, ty1, trTop, trBot, trRim, trackH * 0.5f, 1.f, 0.12f, alfa)) {
		RectV(G.rx0, ty0, G.rx1, ty1, escala(trTop, alfa), escala(trBot, alfa));
		Contorno(G.rx0, ty0, G.rx1 - 1.f, ty1 - 1.f, 1.f, escala(trRim, alfa));
	}

	// 4) Pastilla dorada luminosa (crece sutilmente en hover/arrastre)
	const float thumbBoost = E.arrastre ? 1.f : E.hover_thumb;
	const float thumbH = std::max(10.f, alto * (0.48f + 0.06f * thumbBoost));
	const float thY0 = cy - thumbH * 0.5f;
	const float thY1 = cy + thumbH * 0.5f;
	const float thumbRad = thumbH * 0.5f;

	Brillo({ G.px + G.pw * 0.5f, cy }, std::min(G.pw, alto * 3.8f) * 1.15f,
		   escala(SColor(255, 248, 196, 72), (0.16f + 0.26f * thumbBoost) * alfa));

	const SColor thTop = MezclarColor(SColor(255, 244, 208, 110), SColor(255, 255, 238, 170), thumbBoost);
	const SColor thBot = MezclarColor(SColor(255, 188, 128, 30), SColor(255, 226, 164, 56), thumbBoost);
	const SColor thRim = MezclarColor(SColor(220, 255, 236, 176), SColor(255, 255, 248, 224), thumbBoost);
	if(!PillSDF(G.px, thY0, G.px + G.pw, thY1, thTop, thBot, thRim, thumbRad, 1.f, 0.58f + 0.22f * thumbBoost, alfa)) {
		RectV(G.px, thY0, G.px + G.pw, thY1, escala(thTop, alfa), escala(thBot, alfa));
		Contorno(G.px, thY0, G.px + G.pw - 1.f, thY1 - 1.f, 1.f, escala(thRim, alfa));
	}

	// Micro-lineas de agarre en el centro de la pastilla cuando hay espacio suficiente
	if(G.pw >= thumbH * 2.2f) {
		const float gcx = G.px + G.pw * 0.5f;
		const float gsp = std::max(3.f, thumbH * 0.28f);
		const float gh = thumbH * 0.24f;
		for(int k = -1; k <= 1; ++k) {
			const float gx = gcx + (float)k * gsp;
			Linea(gx, cy - gh, gx, cy + gh, 1.f, escala(SColor(95, 76, 44, 8), alfa));
			Linea(gx + 1.f, cy - gh, gx + 1.f, cy + gh, 1.f, escala(SColor(85, 255, 248, 222), alfa));
		}
	}

	// 5) Separador vertical sutil + chip contador "1-5 / 15"
	const float divX = (G.dx1 + G.cx0) * 0.5f;
	Linea(divX, by0 + 2.f, divX, by1 - 2.f, 1.f, escala(SColor(78, 128, 148, 192), alfa));

	const SColor cntTop(198, 16, 22, 36);
	const SColor cntBot(216, 10, 14, 24);
	const SColor cntRim = MezclarColor(SColor(98, 118, 146, 190), SColor(185, 232, 188, 96), (E.libre || E.arrastre) ? 0.85f : 0.f);
	if(!PillSDF(G.cx0, by0, G.cx1, by1, cntTop, cntBot, cntRim, btnRad, 1.f, 0.22f, alfa)) {
		RectV(G.cx0, by0, G.cx1, by1, escala(cntTop, alfa), escala(cntBot, alfa));
		Contorno(G.cx0, by0, G.cx1 - 1.f, by1 - 1.f, 1.f, escala(cntRim, alfa));
	}

	FuentesPanel();
	if(fMini) {
		const std::wstring rango = TextoRangoLista(lista);
		const SColor txtCol = MezclarColor(SColor(242, 230, 236, 248), SColor(255, 255, 232, 160), (E.libre || E.arrastre) ? 0.7f : 0.f);
		const irr::core::recti rc((irr::s32)G.cx0, (irr::s32)by0, (irr::s32)G.cx1, (irr::s32)by1);
		Texto(fMini, rango, rc, escala(txtCol, alfa), true);
	}
}

// La ventana de EDOPro crece desde el centro al abrirse: mientras tanto no se dibuja nada encima
// (si no, las cartas viajan con los botones y se ve el salto raro); despues aparecen con un fundido corto
bool Creciendo(irr::gui::IGUIElement* win) {
	for(const auto& f : mainGame->fadingList)
		if(f.guiFading == win)
			return true;
	return false;
}
float sel_aparece[2] = { 0, 0 };

float AlfaVentana(int lista, irr::gui::IGUIElement* win, float dt) {
	if(Creciendo(win)) {
		sel_aparece[lista] = 0;
		sel_holo[lista].clear();
		auto& E = est_lista[lista];
		E.arrastre = false;
		E.libre = false;
		E.press_btn = 0;
		E.wheel_accum = 0.f;
		E.hwheel_accum = 0.f;
		E.vis = BarraDe(lista)->isVisible() ? (float)(BarraDe(lista)->getPos() / 10) : 0.f;
		E.objetivo = E.vis;
		return 0;
	}
	sel_aparece[lista] = std::min(1.f, sel_aparece[lista] + dt / 140.f);
	return sel_aparece[lista];
}

// Dibuja las cartas de una lista deslizandose con posicion suave y barra Glassmorphism
void DibujarLista(int lista, irr::gui::CGUIImageButton* const* btns, const std::vector<ClientCard*>& cartas, bool conti, float dt) {
	auto g = mainGame;
	const float alfa = AlfaVentana(lista, VentanaDe(lista), dt);
	auto& E = est_lista[lista];
	const int n = (int)cartas.size();
	auto sb = BarraDe(lista);
	const int idx = (sb && sb->isVisible()) ? sb->getPos() / 10 : 0;
	if(E.n != n) {
		E.n = n;
		E.vis = (float)idx;
		E.objetivo = (float)idx;
		E.libre = false;
		E.arrastre = false;
		E.press_btn = 0;
		E.wheel_accum = 0.f;
		E.hwheel_accum = 0.f;
	}

	// Decaimiento de acumuladores fraccionarios si pasa tiempo sin rueda
	E.wheel_idle_ms += dt;
	if(E.wheel_idle_ms > 260.f) {
		E.wheel_accum = 0.f;
		E.hwheel_accum = 0.f;
	}

	if(!E.arrastre) {
		if(E.libre) {
			E.idle_ms += dt;
			E.vis += (E.objetivo - E.vis) * (1.f - std::exp(-dt / 30.f));
			PonerIndice(lista, (int)std::lround(E.vis));
			if(E.idle_ms > 95.f) {
				E.objetivo = std::round(E.objetivo);
				E.libre = false;
				PonerIndice(lista, (int)std::lround(E.objetivo));
			}
		} else {
			E.objetivo = (float)idx;
			E.vis += ((float)idx - E.vis) * (1.f - std::exp(-dt / 55.f));
			if(std::abs((float)idx - E.vis) < 0.003f)
				E.vis = (float)idx;
		}
	}

	const auto r0 = btns[0]->getAbsolutePosition();
	const float paso = (float)g->Scale(125), w = (float)r0.getWidth(), h = (float)r0.getHeight();
	const float x0 = (float)r0.UpperLeftCorner.X, y0 = (float)r0.UpperLeftCorner.Y;
	const int visibles = std::min(n, 5);
	const float trayX0 = x0 - 4.f;
	const float trayY0 = y0 - 4.f;
	const float trayX1 = x0 + paso * (visibles - 1) + w + 4.f;
	const float trayY1 = y0 + h + 4.f;

	if(alfa > 0.01f && visibles > 0) {
		// Bandeja obsidian moderna detras del carrusel (tapa las imagenes planas de EDOPro)
		const float rad = std::max(6.f, (float)g->Scale(8));
		if(!PillSDF(trayX0, trayY0, trayX1, trayY1,
					SColor(246, 15, 18, 28), SColor(250, 9, 11, 18),
					SColor(102, 98, 114, 152), rad, 1.f, 0.22f, alfa)) {
			RectV(trayX0, trayY0, trayX1, trayY1, escala(SColor(255, 18, 20, 28), alfa), escala(SColor(255, 11, 13, 18), alfa));
		}
	}

	const bool quieta = std::abs((float)idx - E.vis) < 0.05f && !E.arrastre && !E.libre;
	// Las cartas que se deslizan se recortan limpiamente en los bordes de la bandeja
	recorte_x0 = trayX0 + 1.f;
	recorte_x1 = trayX1 - 1.f;
	const auto mPos = g->device->getCursorControl()->getPosition();
	const ClientCard* hovCard = nullptr;
	const int base = (int)std::floor(E.vis);
	for(int k = base - 1; k <= base + 6; ++k) {
		if(k < 0 || k >= n || !cartas[k])
			continue;
		const float rel = (float)k - E.vis;
		const float a = clamp01(1.f + rel * 1.6f) * clamp01(1.f - (rel - (float)(visibles - 1)) * 1.6f);
		if(a <= 0.01f)
			continue;
		const float x = x0 + rel * paso;
		const irr::core::rectf rc(x, y0, x + w, y0 + h);
		if(quieta && alfa > 0.5f && rc.isPointInside(irr::core::vector2df((float)mPos.X, (float)mPos.Y)))
			hovCard = cartas[k];
		CartaLista3D(lista, rc, cartas[k], conti, dt, alfa * a, quieta);
	}
	static const ClientCard* ultHovLista[2] = { nullptr, nullptr };
	if(hovCard != ultHovLista[lista]) {
		if(hovCard && alfa > 0.6f)
			SonidoUltra("card_hover", 55.f);
		ultHovLista[lista] = hovCard;
	}
	recorte_x0 = -1e9f;
	recorte_x1 = 1e9f;

	// Indicadores sutiles en los bordes izquierdo/derecho cuando hay mas cartas fuera de vista
	if(alfa > 0.05f && n > 5) {
		const float maxv = (float)(n - 5);
		const float fadeW = std::max(14.f, (float)g->Scale(18));
		const float midY = (trayY0 + trayY1) * 0.5f;
		const float chevR = std::max(5.f, (float)g->Scale(6));
		const float pulse = 0.72f + 0.28f * std::sin(TiempoSegundos() * 3.4f);

		if(E.vis > 0.05f) {
			const float ea = clamp01(E.vis * 2.5f) * alfa;
			RectH(trayX0 + 1.f, trayY0 + 2.f, trayX0 + fadeW, trayY1 - 2.f,
				  escala(SColor(185, 8, 10, 18), ea), SColor(0, 8, 10, 18));
			DibujarChevron(trayX0 + fadeW * 0.42f, midY, chevR, 1.8f, -1.f,
						   escala(SColor(220, 245, 206, 110), ea * pulse));
		}
		if(E.vis < maxv - 0.05f) {
			const float ea = clamp01((maxv - E.vis) * 2.5f) * alfa;
			RectH(trayX1 - fadeW, trayY0 + 2.f, trayX1 - 1.f, trayY1 - 2.f,
				  SColor(0, 8, 10, 18), escala(SColor(185, 8, 10, 18), ea));
			DibujarChevron(trayX1 - fadeW * 0.42f, midY, chevR, 1.8f, 1.f,
						   escala(SColor(220, 245, 206, 110), ea * pulse));
		}
	}

	if(alfa > 0.01f)
		BarraLista(lista, dt, alfa);
}

bool VentanaListaAbierta(int lista) {
	auto win = VentanaDe(lista);
	return win && win->isTrulyVisible() && win->getRelativePosition().UpperLeftCorner.X > -5000 && !Creciendo(win);
}

bool ListaActivaVisible(int lista) {
	auto sb = BarraDe(lista);
	return sb && sb->isTrulyVisible() && VentanaListaAbierta(lista) && CuantasDe(lista) > 5;
}

bool CerrarSelectorConEsc() {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || IsSettingsOpen() || IsFileSaveOpen() || InspeccionActiva())
		return false;
	// Si hay un dialogo superior (wQuery / wOptions / wMessage), dejar que TeclaMenus maneje Esc
	auto vis = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	if(vis(g->wQuery) || vis(g->wOptions) || vis(g->wMessage))
		return false;

	const int orden[2] = { (g->dField.panel == g->wCardDisplay) ? 1 : 0,
						   (g->dField.panel == g->wCardDisplay) ? 0 : 1 };
	for(int oi = 0; oi < 2; ++oi) {
		const int lista = orden[oi];
		if(!VentanaListaAbierta(lista))
			continue;

		if(lista == 1) {
			// wCardDisplay: visor de Extra Deck / Cementerio / Destierro / Mazo (siempre cerrable)
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			g->HideElement(g->wCardDisplay);
			return true;
		}

		// wCardSelect: cerrar o cancelar segun el tipo de mensaje del duelo sin romper el protocolo
		g->stCardListTip->setVisible(false);
		if(g->dInfo.isReplay) {
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			g->HideElement(g->wCardSelect);
			return true;
		}
		switch(g->dInfo.curMsg) {
		case MSG_WAITING:
		case MSG_SELECT_IDLECMD:
		case MSG_SELECT_BATTLECMD:
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			g->dField.CancelOrFinish();
			return true;
		case MSG_CONFIRM_CARDS:
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			g->HideElement(g->wCardSelect);
			g->actionSignal.Set();
			return true;
		case MSG_SELECT_CHAIN:
			if(!g->dField.chain_forced) {
				if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
				g->HideElement(g->wCardSelect);
				g->dField.ShowCancelOrFinishButton(1);
			}
			return true;
		case MSG_SELECT_CARD:
		case MSG_SELECT_TRIBUTE:
			if(g->dField.selected_cards.empty() && g->dField.select_cancelable) {
				if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
				g->dField.CancelOrFinish();
			}
			return true;
		case MSG_SELECT_UNSELECT_CARD:
			if(g->dField.select_cancelable) {
				if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
				g->dField.CancelOrFinish();
			}
			return true;
		case MSG_SORT_CHAIN:
		case MSG_SORT_CARD:
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			g->dField.CancelOrFinish();
			return true;
		default:
			if(g->btnSelectOK && g->btnSelectOK->isVisible()) {
				if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
				g->HideElement(g->wCardSelect);
			}
			return true;
		}
	}
	return false;
}
} // namespace

// Arrastrar la pastilla, clic en el riel/flechas y rueda del raton (horizontal/vertical/Ctrl+rueda)
bool ClicBarraLista(const irr::SEvent& ev) {
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	const auto& M = ev.MouseInput;
	const int orden[2] = { (mainGame->dField.panel == mainGame->wCardDisplay) ? 1 : 0,
						   (mainGame->dField.panel == mainGame->wCardDisplay) ? 0 : 1 };
	for(int oi = 0; oi < 2; ++oi) {
		const int lista = orden[oi];
		auto& E = est_lista[lista];
		if(!ListaActivaVisible(lista)) {
			E.arrastre = false;
			E.press_btn = 0;
			continue;
		}
		const int n = CuantasDe(lista);
		const float maxv = (float)std::max(1, n - 5);
		const auto G = Geometria(lista);
		const float mx = (float)M.X, my = (float)M.Y;
		const bool en_barra = mx >= G.x0 && mx <= G.x1 && my >= G.y0 - 4.f && my <= G.y1 + 4.f;
		auto Arrastrar = [&]() {
			E.vis = std::clamp((mx - E.agarre - G.rx0) / std::max(1.f, G.rx1 - G.rx0 - G.pw) * maxv, 0.f, maxv);
			E.objetivo = E.vis;
			E.libre = false;
			PonerIndice(lista, (int)std::lround(E.vis));
		};
		switch(M.Event) {
		case irr::EMIE_LMOUSE_PRESSED_DOWN:
			if(!en_barra)
				break;
			if(mx >= G.lx0 && mx <= G.lx1) {
				E.press_btn = -1;
				if(E.vis > 0.02f) {
					AplicarPasoDiscreto(lista, -1);
					SonidoMomento("clic");
				}
			} else if(mx >= G.dx0 && mx <= G.dx1) {
				E.press_btn = 1;
				if(E.vis < maxv - 0.02f) {
					AplicarPasoDiscreto(lista, 1);
					SonidoMomento("clic");
				}
			} else if(mx >= G.rx0 - 4.f && mx <= G.rx1 + 4.f) {
				E.arrastre = true;
				// Sobre la pastilla se agarra donde se toco; en el riel la pastilla salta al raton
				E.agarre = (mx >= G.px && mx <= G.px + G.pw) ? (mx - G.px) : (G.pw * 0.5f);
				Arrastrar();
			}
			return true;
		case irr::EMIE_MOUSE_MOVED:
			if(E.arrastre) {
				Arrastrar();
				return true;
			}
			break;
		case irr::EMIE_LMOUSE_LEFT_UP:
			E.press_btn = 0;
			if(E.arrastre) {
				E.arrastre = false;
				E.objetivo = std::round(E.vis);
				PonerIndice(lista, (int)std::lround(E.objetivo));
				return true;
			}
			if(en_barra)
				return true;
			break;
		case irr::EMIE_MOUSE_WHEEL: {
			const auto rv = VentanaDe(lista)->getAbsolutePosition();
			if(rv.isPointInside({ M.X, M.Y }) || en_barra) {
#if EDOPRO_MACOS
				// En macOS, si el gesto actual del trackpad es predominantemente horizontal, ignorar
				// el ligero desvio vertical accidental (el scroll horizontal nativo lo maneja DibujarSelectores).
				if(EDOPRO_LastScrollWasHorizontal())
					return true;
				if(EDOPRO_LastScrollWasPrecise()) {
					AplicarScrollContinuo(lista, -M.Wheel * 0.37f);
					return true;
				}
#endif
				// Rueda de raton (Windows / Linux / raton en macOS; soporta rueda sola, Ctrl+rueda o Shift+rueda)
				const float w = M.Wheel;
				if(std::fabs(w) >= 0.8f) {
					const int steps = (w > 0.f) ? -std::max(1, (int)std::lround(w)) : std::max(1, (int)std::lround(-w));
					AplicarPasoDiscreto(lista, steps);
				} else {
					E.wheel_accum += w;
					E.wheel_idle_ms = 0.f;
					while(E.wheel_accum >= 0.65f) {
						AplicarPasoDiscreto(lista, -1);
						E.wheel_accum -= 0.65f;
					}
					while(E.wheel_accum <= -0.65f) {
						AplicarPasoDiscreto(lista, 1);
						E.wheel_accum += 0.65f;
					}
				}
				return true;
			}
			break;
		}
		default:
			break;
		}
	}
	return false;
}

bool TeclaBarraLista(const irr::SEvent& ev) {
	if(ev.EventType != irr::EET_KEY_INPUT_EVENT || !ev.KeyInput.PressedDown)
		return false;
	const auto k = ev.KeyInput.Key;
	if(k == irr::KEY_ESCAPE)
		return CerrarSelectorConEsc();
	if(k != irr::KEY_LEFT && k != irr::KEY_RIGHT && k != irr::KEY_HOME && k != irr::KEY_END)
		return false;
	const int orden[2] = { (mainGame->dField.panel == mainGame->wCardDisplay) ? 1 : 0,
						   (mainGame->dField.panel == mainGame->wCardDisplay) ? 0 : 1 };
	for(int oi = 0; oi < 2; ++oi) {
		const int lista = orden[oi];
		if(!ListaActivaVisible(lista))
			continue;
		if(k == irr::KEY_LEFT)
			AplicarPasoDiscreto(lista, -1);
		else if(k == irr::KEY_RIGHT)
			AplicarPasoDiscreto(lista, 1);
		else if(k == irr::KEY_HOME)
			AplicarPasoDiscreto(lista, -CuantasDe(lista));
		else if(k == irr::KEY_END)
			AplicarPasoDiscreto(lista, CuantasDe(lista));
		return true;
	}
	return false;
}

void DibujarSelectores() {
	auto g = mainGame;
	if(!g)
		return;

#if EDOPRO_MACOS
	// Drenar siempre cada frame el scroll horizontal nativo de macOS para evitar acumulaciones viejas
	float hPrecise = 0.f, hDiscrete = 0.f;
	EDOPRO_ConsumeHorizontalScroll(hPrecise, hDiscrete);
#endif

	if(!g->dInfo.isInDuel)
		return;

	// Ocultar las barras legacy grises de Irrlicht; la navegacion moderna se dibuja encima
	OcultarOriginal(g->scrCardList);
	OcultarOriginal(g->scrDisplayList);

#if EDOPRO_MACOS
	if((hPrecise != 0.f || hDiscrete != 0.f) && !IsSettingsOpen() && !IsFileSaveOpen() && !InspeccionActiva()) {
		const auto m = g->device->getCursorControl()->getPosition();
		const int orden[2] = { (g->dField.panel == g->wCardDisplay) ? 1 : 0,
							   (g->dField.panel == g->wCardDisplay) ? 0 : 1 };
		for(int oi = 0; oi < 2; ++oi) {
			const int lista = orden[oi];
			if(!ListaActivaVisible(lista))
				continue;
			const auto rv = VentanaDe(lista)->getAbsolutePosition();
			const auto G = Geometria(lista);
			const bool sobre = rv.isPointInside(m) ||
				((float)m.X >= G.x0 && (float)m.X <= G.x1 && (float)m.Y >= G.y0 - 4.f && (float)m.Y <= G.y1 + 4.f);
			if(!sobre)
				continue;
			if(hPrecise != 0.f)
				AplicarScrollContinuo(lista, -hPrecise * 0.37f);
			if(hDiscrete != 0.f) {
				auto& E = est_lista[lista];
				if(std::fabs(hDiscrete) >= 0.8f) {
					const int steps = (hDiscrete > 0.f) ? -std::max(1, (int)std::lround(hDiscrete))
														: std::max(1, (int)std::lround(-hDiscrete));
					AplicarPasoDiscreto(lista, steps);
					E.hwheel_accum = 0.f;
				} else {
					E.hwheel_accum += hDiscrete;
					E.wheel_idle_ms = 0.f;
					while(E.hwheel_accum >= 0.6f) {
						AplicarPasoDiscreto(lista, -1);
						E.hwheel_accum -= 0.6f;
					}
					while(E.hwheel_accum <= -0.6f) {
						AplicarPasoDiscreto(lista, 1);
						E.hwheel_accum += 0.6f;
					}
				}
			}
			break;
		}
	}
#endif

	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	auto& F = g->dField;
	if(g->wCardSelect->isTrulyVisible() && g->wCardSelect->getRelativePosition().UpperLeftCorner.X > -5000)
		DibujarLista(0, g->btnCardSelect, F.selectable_cards, F.conti_selecting, dt);
	if(g->wCardDisplay->isTrulyVisible() && g->wCardDisplay->getRelativePosition().UpperLeftCorner.X > -5000)
		DibujarLista(1, g->btnCardDisplay, F.display_cards, false, dt);
}

// ---------------------------------------------------------------------------
// Carta del panel de informacion y cartas del selector de posicion, tambien en 3D
// ---------------------------------------------------------------------------
uint32_t codigo_posicion = 0;
namespace {
Holo info_holo, pos_holo[4];
uint32_t info_codigo = 0;
}

void DibujarInfo3D() {
	auto g = mainGame;
	auto img = g->imgCard;
	if(!img)
		return;
	// solo si la carta se ve de verdad (sin otra ventana encima, como la lista de servidores)
	const auto rc = img->getAbsolutePosition();
	auto arriba = g->env->getRootGUIElement()->getElementFromPoint(rc.getCenter());
	const bool a_la_vista = img->isTrulyVisible() && img->getImage() && arriba && (arriba == img || arriba == g->wCardImg);
	img->setColor(a_la_vista ? SColor(0, 255, 255, 255) : SColor(255, 255, 255, 255)); // la plana de EDOPro queda invisible
	if(!a_la_vista)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const auto r = img->getAbsolutePosition();
	const auto m = g->device->getCursorControl()->getPosition();
	const bool encima = r.isPointInside(m);
	const float w = (float)r.getWidth(), h = (float)r.getHeight();
	if(info_codigo != g->showingcard) {
		info_codigo = g->showingcard;
	}
	AvanzarHolo(info_holo, encima, clamp01((m.X - r.UpperLeftCorner.X) / w), clamp01((m.Y - r.UpperLeftCorner.Y) / h), false, 1.f, dt, 0.35f);
	const uint32_t code = g->showingcard;
	const bool tapa = img->getImage() == g->imageManager.tCover[0] || img->getImage() == g->imageManager.tCover[1];
	DibujarCarta3D(img->getImage(), info_holo, (float)r.getCenter().X, (float)r.getCenter().Y, w * 0.97f, h * 0.97f,
				   !tapa && code && CartaEspecial(code), 1.f, false, (int)(code % 7));
}

void DibujarPosicion3D() {
	auto g = mainGame;
	if(!g->dInfo.isInDuel || !g->wPosSelect->isTrulyVisible() || g->wPosSelect->getRelativePosition().UpperLeftCorner.X <= -5000)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	irr::gui::CGUIImageButton* bts[4] = { g->btnPSAU, g->btnPSAD, g->btnPSDU, g->btnPSDD };
	const auto m = g->device->getCursorControl()->getPosition();
	const auto rw = g->wPosSelect->getAbsolutePosition();
	for(int i = 0; i < 4; ++i) {
		auto bt = bts[i];
		if(!bt->isTrulyVisible())
			continue;
		const auto r = bt->getAbsolutePosition();
		RectV((float)r.UpperLeftCorner.X, (float)r.UpperLeftCorner.Y, (float)r.LowerRightCorner.X, (float)r.LowerRightCorner.Y,
			  SColor(255, 24, 24, 28), SColor(255, 16, 16, 19));
		const bool encima = r.isPointInside(m) && rw.isPointInside(m);
		const float caja = (float)std::min(r.getWidth(), r.getHeight());
		const float h = caja * 0.9f, w = h * CARD_IMG_WIDTH_F / CARD_IMG_HEIGHT_F;
		AvanzarHolo(pos_holo[i], encima, clamp01((m.X - r.UpperLeftCorner.X) / (float)r.getWidth()), clamp01((m.Y - r.UpperLeftCorner.Y) / (float)r.getHeight()),
					false, 1.04f, dt, 0.35f);
		const bool boca_arriba = (i == 0 || i == 2) && codigo_posicion;
		auto tex = boca_arriba ? g->imageManager.GetTextureCard(codigo_posicion, imgType::ART) : g->imageManager.tCover[0];
		if(encima)
			Brillo({ (float)r.getCenter().X, (float)r.getCenter().Y }, h * 1.2f, escala(SColor(255, 130, 175, 255), 0.35f));
		giro_carta = i >= 2 ? -1.5707963f : 0.f;
		DibujarCarta3D(tex, pos_holo[i], (float)r.getCenter().X, (float)r.getCenter().Y, w, h, boca_arriba && CartaEspecial(codigo_posicion), 1.f, true,
					   (int)(codigo_posicion % 7));
		giro_carta = 0;
	}
}

// carta 3D suelta para paneles y menus: cada 'id' guarda su propio resorte
void CartaPanel3D(int id, irr::video::ITexture* tex, float x0, float y0, float w, float h, uint32_t code, float alfa, bool vaiven, float lift, bool sombra) {
	struct Estado { Holo H; uint32_t code = 0; };
	static std::unordered_map<int, Estado> estados;
	auto& E = estados[id];
	if(E.code != code) {
		E.code = code;
	}
	const bool enable3D = !gGameConfig || gGameConfig->ultra_card_3d;
	const auto m = mainGame->device->getCursorControl()->getPosition();
	const bool encima = enable3D && !IsSettingsOpen() && m.X >= x0 && m.X <= x0 + w && m.Y >= y0 && m.Y <= y0 + h;
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	AvanzarHolo(E.H, encima, clamp01((m.X - x0) / w), clamp01((m.Y - y0) / h), false, enable3D ? lift : 1.f, dt, 0.78f);
	if(!enable3D) {
		E.H.tx = E.H.ty = E.H.vtx = E.H.vty = 0.f;
		E.H.lift = 1.f;
	}
	DibujarCarta3D(tex, E.H, x0 + w / 2, y0 + h / 2, w, h, code && CartaEspecial(code), alfa, sombra, (int)(code % 7));
}

} // namespace fino
} // namespace ygo

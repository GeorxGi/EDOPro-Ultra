#include "../fino_internal.h"

namespace ygo {
namespace fino {

// ---------------------------------------------------------------------------
// fino_mensajes.inc: cartel de instrucciones al centro, piedra-papel-tijera y su choque
// ---------------------------------------------------------------------------
namespace {
// ---- cartel de instrucciones ("Selecciona...", "Escoge...") arriba-centro debajo del Turno
std::wstring cartel_txt;
float cartel_t = 0;

bool HayModalInstruccionVisible() {
	auto g = mainGame;
	if(!g)
		return false;
	auto vis = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	return vis(g->wQuery) || vis(g->wOptions) || vis(g->wCardSelect) || vis(g->wCardDisplay) ||
		   vis(g->wPosSelect) || vis(g->wHand) || vis(g->wFTSelect) || vis(g->wMessage) ||
		   vis(g->wANNumber) || vis(g->wANCard) || vis(g->wANAttribute) || vis(g->wANRace);
}

} // namespace

void DibujarCartel(float dt) {
	auto g = mainGame;
	if(!g->stHintMsg)
		return;
	OcultarOriginal(g->stHintMsg);
	// la caja para escribir en el chat fuera de duelo (en duelo usa el chat flotante estilo LoL)
	if(!g->dInfo.isInDuel && g->wChat && g->wChat->isVisible()) {
		const auto r = g->wChat->getRelativePosition();
		const irr::s32 x0 = ((irr::s32)g->driver->getScreenSize().Width - r.getWidth()) / 2;
		if(r.UpperLeftCorner.X != x0)
			g->wChat->setRelativePosition(irr::core::vector2di(x0, r.UpperLeftCorner.Y));
	}
	const bool vis = g->stHintMsg->isVisible() && g->dInfo.isInDuel && !HayModalInstruccionVisible();
	const std::wstring txt = vis ? std::wstring(g->stHintMsg->getText()) : L"";
	if(txt.empty()) {
		cartel_t = 0;
		cartel_txt.clear();
		return;
	}
	if(txt != cartel_txt) {
		cartel_txt = txt;
		cartel_t = 0;
	}
	cartel_t += dt;
	FuentesHUD();
	if(!fPan && !fNom)
		return;
	auto* fuente = fPan ? fPan : fNom;
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const float e = easeOutCubic(clamp01(cartel_t / 190.f));
	const float cx = W * 0.5f;

	// Envolver texto si es muy largo para que nunca se salga ni choque con los paneles de LP
	const float maxBoxW = std::min(W * 0.56f, 560.f * s);
	const float padLeft = 34.f * s, padRight = 20.f * s;
	const auto lineas = Envolver(fuente, txt, (int)std::max(120.f * s, maxBoxW - padLeft - padRight));
	int maxLineW = 0;
	for(const auto& l : lineas)
		maxLineW = std::max(maxLineW, AnchoTexto(fuente, l));
	const float lh = 19.f * s;
	const float boxW = std::min(maxBoxW, std::max(190.f * s, (float)maxLineW + padLeft + padRight));
	const float boxH = std::max(30.f * s, (float)lineas.size() * lh + 11.f * s);

	// Ubicado arriba-centro justo debajo del hexagono de Turno (sin tapar tablero ni modales)
	const float slideY = -(1.f - e) * 10.f * s;
	const float x0 = cx - boxW * 0.5f, x1 = cx + boxW * 0.5f;
	const float y0 = 76.f * s + slideY, y1 = y0 + boxH;
	const float cy = (y0 + y1) * 0.5f;

	const float pulso = 0.72f + 0.28f * std::sin(TiempoSegundos() * 3.4f);
	const SColor cOro(255, 240, 196, 78);

	// Halo dorado sutil detras de la capsula
	Brillo({ cx, cy }, boxW * 0.52f, escala(cOro, 0.10f * e * pulso));

	// Capsula Glassmorphism GPU estilo Master Duel
	if(!PanelVidrio(x0, y0, x1, y1,
					SColor(186, 14, 19, 34), SColor(218, 8, 11, 20),
					SColor((irr::u32)(198 * e), 236, 192, 82),
					std::min(15.f, (boxH * 0.5f) / std::max(0.5f, s)), e, 0.92f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(225 * e), 14, 18, 30), SColor((irr::u32)(238 * e), 8, 11, 20));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(195 * e), 232, 188, 78));
	}

	// Indicador luminoso pulsante a la izquierda
	const float dx = x0 + 17.f * s;
	Brillo({ dx, cy }, 18.f * s, escala(cOro, 0.60f * pulso * e));
	if(!PillSDF(dx - 3.6f * s, cy - 3.6f * s, dx + 3.6f * s, cy + 3.6f * s, cOro, SColor(255, 255, 232, 148), SColor(0, 0, 0, 0), 3.6f * s, 0.f, 0.f, e))
		Icono(tDisco, dx, cy, 7.2f * s, SColor((irr::u32)(255 * e), 246, 208, 96));

	// Texto claro y legible centrado en el espacio util
	float ly = y0 + (boxH - (float)lineas.size() * lh) * 0.5f;
	const SColor txtCol((irr::u32)(255 * e), 250, 244, 226);
	for(const auto& l : lineas) {
		Texto(fuente, l, irr::core::recti((int)(x0 + padLeft - 4.f * s), (int)ly, (int)(x1 - padRight + 4.f * s), (int)(ly + lh)), txtCol, true);
		ly += lh;
	}
}

namespace {
// ---- piedra, papel o tijera: tres cartas grandes al centro
// btnHand[0] = tijera (f1), [1] = piedra (f2), [2] = papel (f3); se muestran piedra, papel, tijera
const int ORDEN_MANO[3] = { 1, 2, 0 };
const wchar_t* const NOMBRE_MANO[3] = { L"Tijera", L"Piedra", L"Papel" };
irr::core::recti r_mano[3];
float mano_hover[3] = {};
float manos_t = 0;
int mano_apretada = -1;
} // namespace

void DibujarManos(float dt) {
	auto g = mainGame;
	for(auto& r : r_mano)
		r = irr::core::recti();
	if(!g->wHand || !g->wHand->isVisible()) {
		manos_t = 0;
		return;
	}
	OcultarOriginal(g->wHand);
	manos_t += dt;
	FuentesHUD();
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const float ch = H * 0.3f, cw = ch * 0.695f, gap = cw * 0.28f;
	const float cy = H * 0.5f;
	const auto raton = g->device->getCursorControl()->getPosition();
	// velo para que la eleccion sea lo unico importante
	const float vel = easeOutCubic(clamp01(manos_t / 250.f));
	RectV(0, 0, W, H, SColor((irr::u32)(120 * vel), 0, 0, 8), SColor((irr::u32)(120 * vel), 0, 0, 8));
	if(fNom)
		Texto(fNom, L"Piedra, papel o tijera", irr::core::recti(0, (int)(cy - ch * 0.5f - 46 * s), (int)W, (int)(cy - ch * 0.5f - 16 * s)), SColor((irr::u32)(255 * vel), 255, 220, 130), true);
	for(int k = 0; k < 3; ++k) {
		const int i = ORDEN_MANO[k];
		const float ent = easeOutBack(clamp01((manos_t - k * 70.f) / 380.f));
		const float bx = W / 2 + (k - 1) * (cw + gap);
		const float by = cy + (1 - ent) * H * 0.4f;
		r_mano[i] = irr::core::recti((int)(bx - cw / 2), (int)(by - ch / 2), (int)(bx + cw / 2), (int)(by + ch / 2));
		const bool enc = r_mano[i].isPointInside(raton);
		mano_hover[i] = clamp01(mano_hover[i] + (enc ? dt / 70.f : -dt / 160.f));
		const float hv = easeOutCubic(mano_hover[i]);
		const float esc = (1 + 0.08f * hv) * (mano_apretada == i && enc ? 0.94f : 1.f);
		const float yy = by - 10 * s * hv;
		const float giro = std::sin(reloj / 900.f + k * 2.1f) * 0.025f * (1 - hv);
		const SColor col_luz = k == 0 ? SColor(255, 255, 110, 50) : (k == 1 ? SColor(255, 80, 150, 255) : SColor(255, 70, 230, 130));
		Brillo({ bx, yy }, ch * (1.1f + 0.3f * hv), escala(col_luz, (0.25f + 0.45f * hv) * vel));
		// sombra
		alfa_textura = true;
		QuadRotado(tBrillo, { bx, yy + ch * 0.06f }, cw * 1.5f, ch * 1.3f, 0, SColor((irr::u32)(150 * vel), 0, 0, 0), false);
		alfa_textura = false;
		QuadRotado(mainGame->imageManager.tHand[i], { bx, yy }, cw * esc, ch * esc, giro, SColor((irr::u32)(255 * clamp01(ent)), 255, 255, 255), false);
		if(hv > 0.01f)
			QuadRotado(mainGame->imageManager.tHand[i], { bx, yy }, cw * esc, ch * esc, giro, escala(SColor(255, 255, 255, 255), 0.14f * hv), true);
		if(fNom)
			Texto(fNom, NOMBRE_MANO[i], irr::core::recti((int)(bx - cw), (int)(by + ch / 2 + 8 * s), (int)(bx + cw), (int)(by + ch / 2 + 32 * s)),
				  SColor((irr::u32)(255 * clamp01(ent)), 240, 240, 245), true);
	}
}

bool ClicManos(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g->wHand || !g->wHand->isVisible() || ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	int idx = -1;
	for(int i = 0; i < 3; ++i)
		if(r_mano[i].isPointInside(p))
			idx = i;
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		mano_apretada = idx;
		return idx >= 0;
	}
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP) {
		const int a = mano_apretada;
		mano_apretada = -1;
		if(a >= 0 && a == idx) {
			SonidoMomento("boton_raton");
			irr::SEvent e{};
			e.EventType = irr::EET_GUI_EVENT;
			e.GUIEvent.Caller = g->btnHand[a];
			e.GUIEvent.Element = nullptr;
			e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
			g->device->postEventFromUser(e);
			return true;
		}
		return a >= 0;
	}
	return false;
}

// ---- el choque: las dos cartas se acercan, chocan y la ganadora se agranda (reemplaza el de EDOPro)
// codigo: bits 0-1 tu mano, bits 16-17 la del rival (0 tijera, 1 piedra, 2 papel); cuadro de 0 a 60
void ChoqueManos(uint32_t codigo, float cuadro) {
	auto g = mainGame;
	const int mia = codigo & 0x3, suya = (codigo >> 16) & 0x3;
	if(mia > 2 || suya > 2)
		return;
	FuentesHUD();
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float t = clamp01(cuadro / 60.f);
	const float ch = H * 0.27f, cw = ch * 0.695f;
	const int res = mia == suya ? 0 : ((mia + 2) % 3 == suya ? 1 : -1); // 1 ganaste, -1 perdiste
	const float T_LLEGA = 0.3f, T_EMBISTE = 0.4f;
	// golpe: temblor de pantalla justo despues del choque
	const float tg = (t - T_EMBISTE) / 0.2f;
	const float temblor = (tg > 0 && tg < 1) ? (1 - tg) * H * 0.012f : 0;
	const float sx = std::sin(cuadro * 2.3f) * temblor, sy = std::cos(cuadro * 3.1f) * temblor;
	const float cx = W / 2 + sx, cy = H / 2 + sy;
	// velo
	const float vel = clamp01(t / 0.12f) * clamp01((1 - t) / 0.12f);
	RectV(0, 0, W, H, SColor((irr::u32)(140 * vel), 0, 0, 8), SColor((irr::u32)(140 * vel), 0, 0, 8));
	for(int lado = 0; lado < 2; ++lado) { // 0 rival arriba, 1 tu abajo
		const int mano = lado ? mia : suya;
		const float dir = lado ? 1.f : -1.f;
		float off; // distancia del centro de la carta al centro de la pantalla
		float giro = 0, esc = 1, luz = 0, oscuro = 0;
		if(t < T_LLEGA) {
			const float e = easeOutCubic(t / T_LLEGA);
			off = ch * 0.75f + (1 - e) * H * 0.6f;
			giro = dir * 0.25f * (1 - e);
		} else if(t < T_EMBISTE) {
			// toman impulso hacia atras y embisten
			const float q = (t - T_LLEGA) / (T_EMBISTE - T_LLEGA);
			off = q < 0.45f ? ch * (0.75f + 0.1f * easeOutCubic(q / 0.45f)) : ch * (0.85f - 0.33f * std::pow((q - 0.45f) / 0.55f, 2.f));
		} else {
			const float q = clamp01((t - T_EMBISTE) / 0.25f);
			const bool gana = (res == 1) == (lado == 1) && res != 0;
			const bool pierde = res != 0 && !gana;
			if(res == 0) {
				off = ch * (0.52f + 0.28f * easeOutBack(q)); // empate: rebotan las dos
			} else if(gana) {
				off = ch * (0.52f + 0.08f * easeOutCubic(q));
				esc = 1 + 0.14f * easeOutBack(q);
				luz = q;
			} else {
				off = ch * (0.52f + 0.55f * easeOutCubic(q));
				giro = dir * 0.35f * easeOutCubic(q);
				esc = 1 - 0.12f * q;
				oscuro = q;
			}
			(void)pierde;
		}
		const vector2df c(cx, cy + dir * off);
		const SColor col_lado = lado ? SColor(255, 255, 200, 80) : SColor(255, 255, 80, 60);
		Brillo(c, ch * 1.2f * esc, escala(col_lado, (0.3f + 0.6f * luz) * vel));
		alfa_textura = true;
		QuadRotado(tBrillo, { c.X, c.Y + ch * 0.05f }, cw * 1.5f, ch * 1.3f, 0, SColor((irr::u32)(150 * vel), 0, 0, 0), false);
		alfa_textura = false;
		const irr::u32 v = (irr::u32)(255 * (1 - 0.55f * oscuro));
		QuadRotado(mainGame->imageManager.tHand[mano], c, cw * esc, ch * esc, giro, SColor((irr::u32)(255 * vel), v, v, v), false);
		if(luz > 0)
			QuadRotado(mainGame->imageManager.tHand[mano], c, cw * esc, ch * esc, giro, escala(SColor(255, 255, 240, 200), 0.25f * luz * (1 - luz * 0.5f)), true);
	}
	// destello y onda del choque
	const float tc = (t - (T_EMBISTE - 0.02f)) / 0.22f;
	if(tc > 0 && tc < 1) {
		const float a = 1 - tc;
		Brillo({ cx, cy }, H * (0.18f + 0.35f * easeOutCubic(tc)), escala(SColor(255, 255, 255, 255), a));
		Icono(tAnillo, cx, cy, H * (0.1f + 0.6f * easeOutCubic(tc)), escala(SColor(255, 255, 220, 140), a), true);
		for(int k = 0; k < 12; ++k) {
			const float ang = k * irr::core::PI / 6 + 0.2f;
			const float r = H * (0.05f + 0.28f * easeOutCubic(tc));
			QuadRotado(tBrillo, { cx + std::cos(ang) * r, cy + std::sin(ang) * r * 0.55f }, H * 0.1f * a, H * 0.012f, ang, escala(SColor(255, 255, 230, 160), a), true);
		}
	}
	// resultado
	if(t > T_EMBISTE + 0.08f && fLP) {
		const float q = clamp01((t - T_EMBISTE - 0.08f) / 0.2f);
		const wchar_t* txt = res == 0 ? L"EMPATE" : (res == 1 ? L"¡GANASTE!" : L"PERDISTE");
		const SColor col = res == 0 ? SColor(255, 230, 230, 240) : (res == 1 ? SColor(255, 255, 215, 90) : SColor(255, 255, 90, 80));
		const int wt = AnchoTexto(fLP, txt);
		const float esc_y = H * 0.04f * (1 - easeOutBack(q));
		const irr::u32 A = (irr::u32)(255 * q * vel);
		const irr::core::recti r((int)(W - wt) / 2 - 40, (int)(cy - H * 0.04f - esc_y), (int)(W + wt) / 2 + 40, (int)(cy + H * 0.04f));
		Texto(fLP, txt, r + irr::core::vector2di(2, 3), SColor(A, 0, 0, 0), true);
		Texto(fLP, txt, r, SColor(A, col.getRed(), col.getGreen(), col.getBlue()), true);
	}
}

} // namespace fino
} // namespace ygo

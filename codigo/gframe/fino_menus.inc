// fino_menus.inc: menu de la carta (activar, invocar, colocar...) y preguntas de si/no dibujados con el
// estilo del cliente: botones redondos de carbon y oro. Los originales de EDOPro siguen haciendo el
// trabajo, pero se esconden fuera de la pantalla y se les manda el clic.
namespace {
struct BotonMenu {
	irr::gui::IGUIButton* bt;
	int celda;
	bool principal; // dorado (Si) en vez de gris
	float cx, cy, d;
};
std::vector<BotonMenu> menu_botones;
irr::core::recti menu_rect;      // donde EDOPro puso el menu de la carta
bool menu_activo = false, pregunta_activa = false;
float menu_t = 0, pregunta_t = 0, menu_hover[12] = {};
int menu_apretado = -1;
irr::core::recti pregunta_caja;
// carta a la que se va a responder (se muestra al lado de la pregunta para poder leerla)
uint32_t pregunta_code = 0;
irr::core::recti pregunta_carta;
irr::core::recti pregunta_scroll_track;
std::vector<std::wstring> pregunta_lineas;
int pregunta_wrap = 0;
float pregunta_scroll = 0, pregunta_scroll_obj = 0, pregunta_max_scroll = 0;
float pregunta_line_h = 16.f, pregunta_view_h = 100.f;
bool pregunta_dragging_scroll = false;

bool EsEspanolMenus() {
	if(!gGameConfig || gGameConfig->locale.size() < 2)
		return false;
	const unsigned char c0 = (unsigned char)gGameConfig->locale[0];
	const unsigned char c1 = (unsigned char)gGameConfig->locale[1];
	return (c0 == 'e' || c0 == 'E') && (c1 == 's' || c1 == 'S');
}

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

void BotonRedondo(const BotonMenu& b, float escala_k, float hover, bool apretado, float alfa, float s) {
	const float d = b.d * escala_k * (1 + 0.1f * hover) * (apretado ? 0.92f : 1.f);
	const float cx = b.cx, cy = b.cy;
	if(d < 1)
		return;
	const SColor oro(255, 255, 196, 60);
	if(MedallaAtlas(b.celda, cx, cy, d, std::max(hover, b.principal ? 0.6f : 0.f), apretado, alfa)) {
	} else {
	// resplandor al pasar el raton
	if(hover > 0.01f || b.principal)
		Brillo({ cx, cy }, d * 2.3f, escala(oro, (b.principal ? 0.25f : 0.f) + 0.45f * hover * alfa));
	alfa_textura = true;
	Icono(tDisco, cx, cy + d * 0.06f, d * 1.16f, SColor((irr::u32)(150 * alfa), 0, 0, 0));
	Icono(tDisco, cx, cy, d * 1.1f, SColor((irr::u32)(255 * alfa), 222, 175, 62));
	Icono(tDisco, cx, cy, d * 0.96f, SColor((irr::u32)(255 * alfa), 90, 66, 18));
	Icono(tDisco, cx, cy, d * 0.9f, b.principal ? SColor((irr::u32)(255 * alfa), 236, 182, 50) : SColor((irr::u32)(255 * alfa), 34, 34, 38));
	alfa_textura = false;
	// reflejo arriba y luz abajo para que se vea redondo
	Icono(tDisco, cx, cy - d * 0.2f, d * 0.55f, escala(SColor(255, 255, 255, 255), (b.principal ? 0.22f : 0.12f) * alfa), true);
	Icono(tDisco, cx, cy + d * 0.25f, d * 0.5f, escala(oro, (b.principal ? 0.15f : 0.08f + 0.12f * hover) * alfa), true);
	const SColor ci = b.principal ? SColor((irr::u32)(255 * alfa), 70, 42, 0) : SColor((irr::u32)(255 * alfa), (irr::u32)(240 + 15 * hover), (irr::u32)(225 + 10 * hover), (irr::u32)(170 - 60 * hover));
	IconoAtlas(b.celda, cx, cy, d * 0.5f, ci);
	}
	// nombre debajo, en una pastilla oscura
	if(fMini && b.bt) {
		const std::wstring s0 = b.bt->getText();
		const int w = AnchoTexto(fMini, s0) + (int)(14 * s);
		const float h = 17 * s, y0 = cy + b.d * 0.62f + 3 * s;
		RectV(cx - w / 2.f, y0, cx + w / 2.f, y0 + h, SColor((irr::u32)(225 * alfa), 30, 30, 33), SColor((irr::u32)(225 * alfa), 14, 14, 16));
		Contorno(cx - w / 2.f, y0, cx + w / 2.f - 1, y0 + h - 1, 1, SColor((irr::u32)((110 + 120 * hover) * alfa), 215, 170, 60));
		Texto(fMini, s0, irr::core::recti((int)(cx - w / 2.f), (int)y0, (int)(cx + w / 2.f), (int)(y0 + h)), SColor((irr::u32)(255 * alfa), 240, 236, 225), true);
		// indicador discreto de atajo de teclado en los botones Si / No
		if(pregunta_activa && mainGame && (b.bt == mainGame->btnYes || b.bt == mainGame->btnNo)) {
			const std::wstring hk = (b.bt == mainGame->btnYes) ? L"[Space]" : L"[Del / Esc]";
			const int hw = AnchoTexto(fMini, hk) + (int)(8 * s);
			const float hy0 = y0 + h + 2 * s, hh = 14 * s;
			const SColor hc = (b.bt == mainGame->btnYes)
				? SColor((irr::u32)(205 * alfa), 236, 198, 96)
				: SColor((irr::u32)(185 * alfa), 185, 194, 214);
			Texto(fMini, hk, irr::core::recti((int)(cx - hw / 2.f), (int)hy0, (int)(cx + hw / 2.f), (int)(hy0 + hh)), hc, true);
		}
	}
}

void ArmarMenuCarta(float s) {
	auto g = mainGame;
	menu_botones.clear();
	struct Par { irr::gui::IGUIButton* bt; int celda; };
	const Par pares[] = { { g->btnActivate, 42 }, { g->btnSummon, 43 }, { g->btnSPSummon, 44 }, { g->btnMSet, 45 }, { g->btnSSet, 45 },
		{ g->btnRepos, 46 }, { g->btnAttack, 47 }, { g->btnShowList, 48 }, { g->btnOperation, 49 }, { g->btnReset, 50 } };
	for(const auto& p : pares)
		if(p.bt && p.bt->isVisible())
			menu_botones.push_back({ p.bt, p.celda, false, 0, 0, 0 });
	const int n = (int)menu_botones.size();
	const float d = 42 * s, paso = 84 * s;
	// fila centrada justo encima de la carta tocada (si no se sabe cual, donde EDOPro ponia el menu)
	float cx = (float)menu_rect.getCenter().X;
	float cy = (float)menu_rect.LowerRightCorner.Y - d * 0.9f;
	vector2df q[4];
	if(g->dField.clicked_card && EsquinasCampo(g->dField.clicked_card, q)) {
		cx = (q[0].X + q[1].X + q[2].X + q[3].X) / 4;
		const float arriba = std::min(std::min(q[0].Y, q[1].Y), std::min(q[2].Y, q[3].Y));
		// el nombre de cada boton va debajo del circulo: se deja su espacio antes de la carta
		cy = std::max(d, arriba - 24 * s - d * 0.62f);
	}
	const float W = (float)g->driver->getScreenSize().Width;
	float x0 = cx - (n - 1) * paso / 2;
	x0 = std::max(d, std::min(x0, W - d - (n - 1) * paso));
	for(int i = 0; i < n; ++i) {
		auto& b = menu_botones[i];
		b.cx = x0 + i * paso;
		b.cy = cy;
		b.d = d;
	}
}

void ArmarPregunta(float s) {
	auto g = mainGame;
	menu_botones.clear();
	const float W = (float)g->driver->getScreenSize().Width, H = (float)g->driver->getScreenSize().Height;
	const float ancho = 360 * s;
	const std::wstring msg = g->stQMessage ? g->stQMessage->getText() : L"";
	const auto lineas = fPan ? Envolver(fPan, msg, (int)(ancho - 40 * s)) : std::vector<std::wstring>{ msg };
	const float lh = 20 * s;
	const float alto = 46 * s + lineas.size() * lh + 108 * s;
	// si es para responder en cadena, la carta que se activo va a la derecha y la pregunta se corre
	uint32_t code = 0;
	if(g->dInfo.curMsg == MSG_SELECT_CHAIN && !g->dField.chains.empty())
		code = g->dField.chains.back().code;
	if(code != pregunta_code) {
		pregunta_code = code;
		pregunta_wrap = 0;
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
	const float by = y0 + alto - 60 * s;
	const float bx = x0 + ancho / 2;
	menu_botones.push_back({ g->btnYes, 51, true, bx - 62 * s, by, 38 * s });
	menu_botones.push_back({ g->btnNo, 52, false, bx + 62 * s, by, 38 * s });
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
			Texto(fMini, EsEspanolMenus() ? L"Se está activando: ¿respondes?" : L"Activating: respond?", irr::core::recti((int)tx0, (int)(y + 4 * s), (int)(x1 - 8 * s), (int)(y + 22 * s)), SColor((irr::u32)(220 * a), 200, 205, 215));
	}
	// efecto completo abajo (con rueda lineal del raton o arrastre de barra)
	if(!fTexto)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const irr::core::recti rt((int)(x0 + 14 * s), (int)(cy0 + ch + 10 * s), (int)(x1 - 20 * s), (int)(y1 - 10 * s));
	if(pregunta_wrap != rt.getWidth()) {
		pregunta_wrap = rt.getWidth();
		const auto txt = gDataManager->GetText(pregunta_code);
		pregunta_lineas = Envolver(fTexto, std::wstring(txt.data(), txt.size()), rt.getWidth());
	}
	const int lh = (int)(fTexto->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.08f);
	pregunta_line_h = (float)std::max(lh, 10);
	pregunta_view_h = (float)rt.getHeight();
	pregunta_max_scroll = std::max(0.f, (float)(lh * pregunta_lineas.size()) - rt.getHeight());
	pregunta_scroll_obj = std::max(0.f, std::min(pregunta_scroll_obj, pregunta_max_scroll));
	if(pregunta_dragging_scroll)
		pregunta_scroll = pregunta_scroll_obj;
	else
		pregunta_scroll += (pregunta_scroll_obj - pregunta_scroll) * std::min(1.f, dt / 80.f);
	int y = rt.UpperLeftCorner.Y - (int)pregunta_scroll;
	for(const auto& l : pregunta_lineas) {
		if(y + lh >= rt.UpperLeftCorner.Y && y <= rt.LowerRightCorner.Y)
			fTexto->drawustring(irr::core::ustring(l.c_str()), irr::core::recti(rt.UpperLeftCorner.X, y, rt.LowerRightCorner.X, y + lh), SColor((irr::u32)(255 * a), 240, 242, 248), false, true, &rt);
		y += lh;
	}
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
	// velo oscuro detras, panel de carbon con filo dorado y brillo arriba
	RectV(0, 0, (float)g->driver->getScreenSize().Width, (float)g->driver->getScreenSize().Height, SColor((irr::u32)(70 * a), 0, 0, 0), SColor((irr::u32)(70 * a), 0, 0, 0));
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
} // namespace

void DibujarMenus() {
	auto g = mainGame;
	if(!g->dInfo.isInDuel) {
		menu_activo = pregunta_activa = false;
		return;
	}
	FuentesHUD();
	FuentesPanel();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const float s = (float)g->driver->getScreenSize().Height / 640.f;
	const auto raton = g->device->getCursorControl()->getPosition();
	// ventanas de escoger, buscar y anunciar: siempre en el centro de la pantalla
	{
		const auto sz = g->driver->getScreenSize();
		for(irr::gui::IGUIElement* w : { (irr::gui::IGUIElement*)g->wHand, (irr::gui::IGUIElement*)g->wFTSelect, (irr::gui::IGUIElement*)g->wMessage,
				(irr::gui::IGUIElement*)g->wOptions, (irr::gui::IGUIElement*)g->wPosSelect, (irr::gui::IGUIElement*)g->wCardSelect,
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
	// la pregunta tiene prioridad sobre el menu de la carta
	irr::core::recti tmp;
	EsconderGuardando(g->wQuery, tmp);
	EsconderGuardando(g->wCmdMenu, menu_rect);
	static bool antes_q = false, antes_m = false;
	const bool vq = g->wQuery && g->wQuery->isVisible(), vm = g->wCmdMenu && g->wCmdMenu->isVisible();
	if(vq && !antes_q)
		pregunta_t = 0;
	if(vm && !antes_m)
		menu_t = 0;
	antes_q = vq;
	antes_m = vm;
	pregunta_activa = vq;
	menu_activo = !pregunta_activa && vm;
	if(pregunta_activa) {
		ArmarPregunta(s);
		DibujarPregunta(dt, s);
	} else if(menu_activo) {
		ArmarMenuCarta(s);
		menu_t = std::min(1.f, menu_t + dt / 200.f);
	} else {
		menu_botones.clear();
		menu_apretado = -1;
		return;
	}
	for(size_t i = 0; i < menu_botones.size(); ++i) {
		const auto& b = menu_botones[i];
		const bool encima = (raton.X - b.cx) * (raton.X - b.cx) + (raton.Y - b.cy) * (raton.Y - b.cy) < b.d * b.d * 0.36f;
		float& h = menu_hover[std::min<size_t>(i, 11)];
		h = clamp01(h + (encima ? dt : -dt) / 110.f);
		float k = 1, alfa = 1;
		if(menu_activo) {
			// aparecen uno tras otro con un pequeno rebote
			const float ki = clamp01((menu_t * 200.f - i * 35.f) / 150.f);
			k = EaseOutBack(ki);
			alfa = ki;
		} else {
			alfa = easeOutCubic(pregunta_t);
		}
		BotonRedondo(b, k, h, menu_apretado == (int)i && encima, alfa, s);
	}
}

bool ClicMenus(const irr::SEvent& ev) {
	if(menu_botones.empty() || (!menu_activo && !pregunta_activa))
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	int idx = -1;
	for(size_t i = 0; i < menu_botones.size(); ++i) {
		const auto& b = menu_botones[i];
		if((p.X - b.cx) * (p.X - b.cx) + (p.Y - b.cy) * (p.Y - b.cy) < b.d * b.d * 0.36f)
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
			return DispararBoton(esSi ? g->btnYes : g->btnNo);
		}
		return false;
	}

	// 2. Mensaje de aviso en duelo (wMessage)
	if(g->wMessage && g->wMessage->isVisible() && g->btnMsgOK) {
		if(esSi || k == irr::KEY_ESCAPE)
			return DispararBoton(g->btnMsgOK);
		return false;
	}

	// 3. Cancelar cadena cuando el juego muestra directamente el boton Cancelar en MSG_SELECT_CHAIN
	if(esNo && g->dInfo.curMsg == MSG_SELECT_CHAIN && g->btnCancelOrFinish && g->btnCancelOrFinish->isVisible()) {
		return DispararBoton(g->btnCancelOrFinish);
	}

	return false;
}

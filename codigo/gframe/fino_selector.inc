// EDOPro Fino: ventanas de escoger y de mirar cartas con cartas en 3D y barra de desplazamiento propia
// (se incluye dentro de namespace fino en fino_fx.cpp). Los botones de EDOPro siguen debajo recibiendo
// los clics; aqui solo se dibuja encima.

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

// estado de cada lista: posicion visible (en cartas, con decimales) y arrastre de la pastilla
struct EstadoLista {
	float vis = 0;
	bool arrastre = false;
	float agarre = 0;
	int n = 0;
};
EstadoLista est_lista[2];

irr::gui::IGUIScrollBar* BarraDe(int lista) { return lista ? mainGame->scrDisplayList : mainGame->scrCardList; }
int CuantasDe(int lista) { return (int)(lista ? mainGame->dField.display_cards.size() : mainGame->dField.selectable_cards.size()); }
irr::gui::IGUIElement* VentanaDe(int lista) { return lista ? mainGame->wCardDisplay : mainGame->wCardSelect; }

struct GeoBarra { float x0, y0, x1, y1, rx0, rx1, alto, pw, px; };
GeoBarra Geometria(int lista) {
	auto sb = BarraDe(lista);
	const auto r = sb->getAbsolutePosition();
	GeoBarra G;
	G.x0 = (float)r.UpperLeftCorner.X; G.y0 = (float)r.UpperLeftCorner.Y; G.x1 = (float)r.LowerRightCorner.X; G.y1 = (float)r.LowerRightCorner.Y;
	G.alto = G.y1 - G.y0;
	G.rx0 = G.x0 + G.alto; G.rx1 = G.x1 - G.alto;
	const int n = std::max(CuantasDe(lista), 6);
	const float riel = G.rx1 - G.rx0;
	// la pastilla mide lo que se ve (5 cartas) entre el total: con pocas cartas es larga, con muchas es corta
	G.pw = std::clamp(riel * 5.f / (float)n, G.alto * 1.6f, riel * 0.9f);
	const float maxv = (float)std::max(1, CuantasDe(lista) - 5);
	G.px = G.rx0 + (riel - G.pw) * std::clamp(est_lista[lista].vis / maxv, 0.f, 1.f);
	return G;
}

// mueve la barra de EDOPro a la carta 'idx' y le avisa para que cambie los botones
void PonerIndice(int lista, int idx) {
	auto sb = BarraDe(lista);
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

// barra de desplazamiento: riel oscuro con una pastilla dorada del largo justo
void BarraLista(int lista) {
	auto sb = BarraDe(lista);
	if(!sb || !sb->isTrulyVisible())
		return;
	const auto G = Geometria(lista);
	const float cy = (G.y0 + G.y1) / 2, alto = G.alto;
	RectV(G.x0 - 1, G.y0 - 1, G.x1 + 1, G.y1 + 1, SColor(255, 20, 20, 24), SColor(255, 20, 20, 24));
	const float grosor = std::max(3.f, alto * 0.22f);
	RectV(G.rx0, cy - grosor / 2, G.rx1, cy + grosor / 2, SColor(255, 58, 56, 62), SColor(255, 38, 37, 42));
	for(int lado = 0; lado < 2; ++lado) {
		const float ax = lado ? G.x1 - alto / 2 : G.x0 + alto / 2, d = alto * 0.22f, sg = lado ? 1.f : -1.f;
		Linea(ax - sg * d * 0.5f, cy - d, ax + sg * d * 0.5f, cy, 2, SColor(255, 215, 170, 60));
		Linea(ax + sg * d * 0.5f, cy, ax - sg * d * 0.5f, cy + d, 2, SColor(255, 215, 170, 60));
	}
	const auto m = mainGame->device->getCursorControl()->getPosition();
	const bool encima = est_lista[lista].arrastre || (m.X >= G.px && m.X <= G.px + G.pw && m.Y >= G.y0 && m.Y <= G.y1);
	Brillo({ G.px + G.pw / 2, cy }, std::min(G.pw, alto * 4) * 1.2f, escala(SColor(255, 255, 190, 60), encima ? 0.4f : 0.18f));
	const SColor c0 = encima ? SColor(255, 255, 235, 150) : SColor(255, 255, 220, 120), c1 = encima ? SColor(255, 225, 165, 50) : SColor(255, 200, 140, 30);
	RectV(G.px, cy - alto * 0.32f, G.px + G.pw, cy + alto * 0.32f, c0, c1);
	Contorno(G.px, cy - alto * 0.32f, G.px + G.pw - 1, cy + alto * 0.32f - 1, 1, SColor(255, 255, 240, 190));
}

// la ventana de EDOPro crece desde el centro al abrirse: mientras tanto no se dibuja nada encima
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
		est_lista[lista].arrastre = false;
		est_lista[lista].vis = BarraDe(lista)->isVisible() ? (float)(BarraDe(lista)->getPos() / 10) : 0.f;
		return 0;
	}
	sel_aparece[lista] = std::min(1.f, sel_aparece[lista] + dt / 140.f);
	return sel_aparece[lista];
}

// dibuja las cartas de una lista deslizandose con la posicion suave
void DibujarLista(int lista, irr::gui::CGUIImageButton* const* btns, const std::vector<ClientCard*>& cartas, bool conti, float dt) {
	auto g = mainGame;
	const float alfa = AlfaVentana(lista, VentanaDe(lista), dt);
	auto& E = est_lista[lista];
	const int n = (int)cartas.size();
	if(E.n != n) {
		E.n = n;
		E.vis = 0;
		E.arrastre = false;
	}
	auto sb = BarraDe(lista);
	const int idx = sb->isVisible() ? sb->getPos() / 10 : 0;
	if(!E.arrastre) {
		E.vis += ((float)idx - E.vis) * (1.f - std::exp(-dt / 55.f));
		if(std::abs((float)idx - E.vis) < 0.003f)
			E.vis = (float)idx;
	}
	const auto r0 = btns[0]->getAbsolutePosition();
	const float paso = (float)g->Scale(125), w = (float)r0.getWidth(), h = (float)r0.getHeight();
	const float x0 = (float)r0.UpperLeftCorner.X, y0 = (float)r0.UpperLeftCorner.Y;
	const int visibles = std::min(n, 5);
	if(alfa > 0.01f && visibles > 0) // tapa las imagenes planas de EDOPro
		RectV(x0 - 3, y0 - 3, x0 + paso * (visibles - 1) + w + 3, y0 + h + 3, SColor(255, 24, 24, 28), SColor(255, 16, 16, 19));
	const bool quieta = std::abs((float)idx - E.vis) < 0.05f && !E.arrastre;
	// las cartas que se deslizan no pasan del borde de la ventana
	recorte_x0 = x0 - 3;
	recorte_x1 = x0 + paso * (visibles - 1) + w + 3;
	const int base = (int)std::floor(E.vis);
	for(int k = base - 1; k <= base + 6; ++k) {
		if(k < 0 || k >= n || !cartas[k])
			continue;
		const float rel = (float)k - E.vis;
		const float a = clamp01(1.f + rel * 1.6f) * clamp01(1.f - (rel - (float)(visibles - 1)) * 1.6f);
		if(a <= 0.01f)
			continue;
		const float x = x0 + rel * paso;
		CartaLista3D(lista, irr::core::rectf(x, y0, x + w, y0 + h), cartas[k], conti, dt, alfa * a, quieta);
	}
	recorte_x0 = -1e9f;
	recorte_x1 = 1e9f;
	if(alfa > 0)
		BarraLista(lista);
}
} // namespace

// arrastrar la pastilla, clic en el riel, flechas y rueda del raton
bool ClicBarraLista(const irr::SEvent& ev) {
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	const auto& M = ev.MouseInput;
	for(int lista = 0; lista < 2; ++lista) {
		auto sb = BarraDe(lista);
		auto& E = est_lista[lista];
		if(!sb || !sb->isTrulyVisible() || VentanaDe(lista)->getRelativePosition().UpperLeftCorner.X <= -5000) {
			E.arrastre = false;
			continue;
		}
		const int n = CuantasDe(lista);
		const float maxv = (float)std::max(1, n - 5);
		const auto G = Geometria(lista);
		const float mx = (float)M.X, my = (float)M.Y;
		const bool en_barra = mx >= G.x0 && mx <= G.x1 && my >= G.y0 - 4 && my <= G.y1 + 4;
		auto Arrastrar = [&]() {
			E.vis = std::clamp((mx - E.agarre - G.rx0) / std::max(1.f, G.rx1 - G.rx0 - G.pw) * maxv, 0.f, maxv);
			PonerIndice(lista, (int)std::lround(E.vis));
		};
		switch(M.Event) {
		case irr::EMIE_LMOUSE_PRESSED_DOWN:
			if(!en_barra)
				break;
			if(mx < G.rx0)
				PonerIndice(lista, sb->getPos() / 10 - 1);
			else if(mx > G.rx1)
				PonerIndice(lista, sb->getPos() / 10 + 1);
			else {
				E.arrastre = true;
				// sobre la pastilla se agarra donde se toco; en el riel la pastilla salta al raton
				E.agarre = (mx >= G.px && mx <= G.px + G.pw) ? mx - G.px : G.pw / 2;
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
			if(E.arrastre) {
				E.arrastre = false;
				return true;
			}
			if(en_barra)
				return true;
			break;
		case irr::EMIE_MOUSE_WHEEL: {
			const auto rv = VentanaDe(lista)->getAbsolutePosition();
			if(rv.isPointInside({ M.X, M.Y })) {
				PonerIndice(lista, sb->getPos() / 10 + (M.Wheel > 0 ? -1 : 1));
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

void DibujarSelectores() {
	auto g = mainGame;
	if(!g->dInfo.isInDuel)
		return;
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
	const auto m = mainGame->device->getCursorControl()->getPosition();
	const bool encima = m.X >= x0 && m.X <= x0 + w && m.Y >= y0 && m.Y <= y0 + h;
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	AvanzarHolo(E.H, encima, clamp01((m.X - x0) / w), clamp01((m.Y - y0) / h), false, lift, dt, 0.35f);
	DibujarCarta3D(tex, E.H, x0 + w / 2, y0 + h / 2, w, h, code && CartaEspecial(code), alfa, sombra, (int)(code % 7));
}

// EDOPro Fino: inspeccionar carta (se incluye dentro de namespace fino en fino_fx.cpp)
// Doble clic en una carta (campo, mano o ventanas de cartas): sale en grande, se inclina en 3D
// siguiendo el raton y, si es de las fuertes, lleva brillo holografico.

namespace {
struct Inspeccion {
	bool activa = false;
	uint32_t code = 0;
	float t = 0;           // ms desde que se abrio
	float cierre = -1;     // ms desde que se pidio cerrar (-1 = abierta)
	Holo holo;             // inclinacion, luz y escala con resorte
	bool especial = false;
} I;

bool CartaEspecial(uint32_t code) {
	const auto* d = gDataManager->GetCardData(code);
	if(!d || !(d->type & TYPE_MONSTER))
		return false;
	return (d->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL)) || (int32_t)d->attack >= 2500 || (int)(d->level & 0xff) >= 7;
}

uint32_t CartaBajoRaton(irr::core::vector2di p) {
	auto g = mainGame;
	// ventanas de escoger o de mirar cartas: la que se esta mostrando en el panel
	if(auto el = g->env->getRootGUIElement()->getElementFromPoint(p)) {
		const int id = el->getID();
		if((id >= BUTTON_CARD_0 && id < BUTTON_CARD_0 + 5) || (id >= BUTTON_DISPLAY_0 && id < BUTTON_DISPLAY_0 + 5))
			return g->showingcard;
	}
	auto c = g->dField.hovered_card;
	if(c && c->code && (c->position & POS_FACEUP || c->controler == 0 || c->location == LOCATION_HAND))
		return c->code;
	return 0;
}
} // namespace

void AbrirInspeccion(uint32_t code) {
	if(!code)
		return;
	I = Inspeccion{};
	I.activa = true;
	I.code = code;
	I.especial = CartaEspecial(code);
	mainGame->ShowCardInfo(code);
	SonidoMomento("boton_raton");
}

bool ClicInspeccion(const irr::SEvent& ev) {
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
		if(I.activa && I.cierre < 0 && ev.KeyInput.PressedDown && ev.KeyInput.Key == irr::KEY_ESCAPE) {
			I.cierre = 0;
			return true;
		}
		return false;
	}
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	if(I.activa) {
		// abierta: cualquier clic la cierra y nada pasa al tablero
		if(I.cierre < 0 && I.t > 250 && (ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN || ev.MouseInput.Event == irr::EMIE_RMOUSE_PRESSED_DOWN))
			I.cierre = 0;
		// mientras se mira la carta el raton no toca nada del tablero (ni al moverlo)
		mainGame->dField.hovered_card = nullptr;
		return true;
	}
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_DOUBLE_CLICK) {
		if(const uint32_t code = CartaBajoRaton({ ev.MouseInput.X, ev.MouseInput.Y })) {
			AbrirInspeccion(code);
			return true;
		}
	}
	return false;
}

void DibujarInspeccion() {
	// prueba: FINO_VER_CARTA=<codigo> la abre sola al empezar el duelo
	static bool probada = false;
	if(!probada && mainGame->dInfo.isInDuel) {
		probada = true;
		if(const wchar_t* v = _wgetenv(L"FINO_VER_CARTA"))
			AbrirInspeccion((uint32_t)_wtoi(v));
	}
	if(I.activa && I.t > 4000 && _wgetenv(L"FINO_VER_CARTA"))
		I.t = 4000; // en la prueba se queda abierta
	if(!I.activa)
		return;
	auto g = mainGame;
	if(!g->dInfo.isInDuel) {
		I.activa = false;
		return;
	}
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	I.t += dt;
	if(I.cierre >= 0) {
		I.cierre += dt;
		if(I.cierre >= 180) {
			I.activa = false;
			return;
		}
	}
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float abre = easeOutBack(clamp01(I.t / 320.f));
	const float a = clamp01(I.t / 160.f) * (I.cierre >= 0 ? 1 - clamp01(I.cierre / 180.f) : 1);
	// velo oscuro
	RectV(0, 0, W, H, SColor((irr::u32)(170 * a), 0, 0, 0), SColor((irr::u32)(200 * a), 0, 0, 0));
	// carta en 3D de verdad (HoloCard): se inclina hacia el raton cuando esta encima y se mece sola si no
	const auto m = g->device->getCursorControl()->getPosition();
	const float esc = 0.7f + 0.3f * abre;
	const float h = H * 0.74f * esc, w = h / 1.4583f;
	const float cx = W / 2, cy = H / 2;
	const bool dentro = std::fabs(m.X - cx) < w * 0.6f && std::fabs(m.Y - cy) < h * 0.6f;
	AvanzarHolo(I.holo, dentro, clamp01((m.X - (cx - w / 2)) / w), clamp01((m.Y - (cy - h / 2)) / h), true, 1.04f, dt);
	Brillo({ cx, cy }, h * 1.3f, escala(I.especial ? SColor(255, 255, 200, 90) : SColor(255, 120, 160, 220), 0.22f * a));
	DibujarCarta3D(g->imageManager.GetTextureCard(I.code, imgType::ART), I.holo, cx, cy, w, h, I.especial, a, true, (int)(I.code % 7));
	if(fMini) {
		const std::wstring ayuda = L"Mueve el ratón para girarla · clic para cerrar";
		const int aw = AnchoTexto(fMini, ayuda);
		Texto(fMini, ayuda, irr::core::recti((int)(cx - aw / 2.f), (int)(H * 0.93f), (int)(cx + aw / 2.f + 4), (int)(H * 0.97f)), SColor((irr::u32)(200 * a), 220, 222, 230));
	}
}

// ---- mano en 3D: la carta bajo el raton se inclina como la HoloCard (resorte, 14 grados) ----
namespace {
struct ManoHolo { float rx = 0, ry = 0, vrx = 0, vry = 0; uint32_t visto = 0; };
std::unordered_map<const ClientCard*, ManoHolo> mano_holo;
}

bool InclinarMano(const ClientCard* c, float* m16) {
	auto g = mainGame;
	if(!c || c->location != LOCATION_HAND || c->is_moving || !g->dInfo.isInDuel) {
		if(c)
			mano_holo.erase(c);
		return false;
	}
	const bool encima = g->dField.hovered_card == c && !I.activa;
	auto it = mano_holo.find(c);
	if(it == mano_holo.end()) {
		if(!encima)
			return false;
		it = mano_holo.emplace(c, ManoHolo{}).first;
	}
	ManoHolo& S = it->second;
	irr::core::matrix4 M;
	std::memcpy(M.pointer(), m16, sizeof(float) * 16);
	// tamano y centro de la carta en su propio espacio
	const auto* v = matManager.vCardFront;
	float x0 = v[0].Pos.X, x1 = x0, y0 = v[0].Pos.Y, y1 = y0;
	for(int k = 1; k < 4; ++k) {
		x0 = std::min(x0, v[k].Pos.X); x1 = std::max(x1, v[k].Pos.X);
		y0 = std::min(y0, v[k].Pos.Y); y1 = std::max(y1, v[k].Pos.Y);
	}
	const irr::core::vector3df centro((x0 + x1) / 2, (y0 + y1) / 2, 0);
	const irr::core::vector3df ex((x1 - x0) / 2, 0, 0), ey(0, (y1 - y0) / 2, 0);
	auto Mundo = [&](const irr::core::matrix4& T, irr::core::vector3df p) { T.transformVect(p); return p; };
	auto Girada = [&](float rx, float ry) {
		irr::core::matrix4 a, r, b;
		a.setTranslation(centro);
		r.setRotationRadians({ rx, ry, 0 });
		b.setTranslation(-centro);
		return M * a * r * b;
	};
	float tx = 0, ty = 0;
	if(encima) {
		// donde esta el raton sobre la carta, de -1 a 1 en cada eje de la carta
		const auto C = Pantalla(Mundo(M, centro));
		const auto A = Pantalla(Mundo(M, centro + ex)) - C, B = Pantalla(Mundo(M, centro + ey)) - C;
		const auto mp = g->device->getCursorControl()->getPosition();
		const float dx = mp.X - C.X, dy = mp.Y - C.Y;
		const float det = A.X * B.Y - A.Y * B.X;
		if(std::fabs(det) > 1e-3f) {
			const float s = std::max(-1.f, std::min(1.f, (dx * B.Y - dy * B.X) / det));
			const float t = std::max(-1.f, std::min(1.f, (A.X * dy - A.Y * dx) / det));
			// el lado bajo el raton se hunde (se aleja de la camara)
			const auto cam = g->camera->getAbsolutePosition();
			auto Aleja = [&](float rx, float ry, const irr::core::vector3df& lado) {
				return Mundo(Girada(rx, ry), centro + lado).getDistanceFrom(cam) > Mundo(M, centro + lado).getDistanceFrom(cam) ? 1.f : -1.f;
			};
			const float MAX = 14.f * 3.14159265f / 180.f;
			ty = s * MAX * Aleja(0, 0.2f, ex);
			tx = t * MAX * Aleja(0.2f, 0, ey);
		}
	}
	const float dt = std::min<uint32_t>(g->delta_time, 50) / 1000.f;
	for(int paso = 0; paso < 4; ++paso) {
		const float h = dt / 4;
		S.vrx += (150 * (tx - S.rx) - 16 * S.vrx) * h;
		S.vry += (150 * (ty - S.ry) - 16 * S.vry) * h;
		S.rx += S.vrx * h;
		S.ry += S.vry * h;
	}
	if(!encima && std::fabs(S.rx) + std::fabs(S.ry) + std::fabs(S.vrx) + std::fabs(S.vry) < 1e-3f) {
		mano_holo.erase(it);
		return false;
	}
	const auto R = Girada(S.rx, S.ry);
	std::memcpy(m16, R.pointer(), sizeof(float) * 16);
	return true;
}

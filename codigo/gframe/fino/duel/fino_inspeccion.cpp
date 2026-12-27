#include "../fino_internal.h"

namespace ygo {
namespace fino {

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

} // namespace

bool CartaEspecial(uint32_t code) {
	const auto* d = gDataManager->GetCardData(code);
	if(!d || !(d->type & TYPE_MONSTER))
		return false;
	return (d->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL)) || (int32_t)d->attack >= 2500 || (int)(d->level & 0xff) >= 7;
}

namespace {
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

bool InspeccionActiva() {
	return I.activa;
}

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
		const std::wstring ayuda = Tr(L"Move cursor to tilt · click to close", L"Mueve el ratón para girarla · clic para cerrar");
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
	if(!c || c->location != LOCATION_HAND || c->is_moving || !g->dInfo.isInDuel || (gGameConfig && !gGameConfig->ultra_card_3d)) {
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

bool DrawFieldCard(const ClientCard* pcard, irr::video::ITexture* tex, bool isFront, const float* worldMat16) {
	auto* g = mainGame;
	if(!g || !g->driver || !g->camera || !pcard || !tex || !worldMat16)
		return false;
	if(gGameConfig && !gGameConfig->ultra_card_3d)
		return false;
	auto* driver = g->driver;
	if(!shaders::EnsureCardShader(driver))
		return false;

	const float alpha = clamp01(pcard->curAlpha / 255.f);
	if(alpha <= 0.004f)
		return true;

	irr::core::matrix4 M;
	std::memcpy(M.pointer(), worldMat16, sizeof(float) * 16);

	irr::core::vector3df centro(0.f, 0.f, 0.f);
	M.transformVect(centro);
	irr::core::vector3df tx(isFront ? 1.f : -1.f, 0.f, 0.f);
	irr::core::vector3df ty(0.f, 1.f, 0.f);
	irr::core::vector3df n(0.f, 0.f, isFront ? 1.f : -1.f);
	M.rotateVect(tx);
	M.rotateVect(ty);
	M.rotateVect(n);
	if(tx.getLengthSQ() > 1e-8f) tx.normalize();
	if(ty.getLengthSQ() > 1e-8f) ty.normalize();
	if(n.getLengthSQ() > 1e-8f) n.normalize();

	const irr::core::vector3df camPos = g->camera->getAbsolutePosition();
	const float tSec = TiempoSegundos();
	const float cardSeed = (float)(pcard->code % 97u) * 0.23f;

	const bool inHand = (pcard->location == LOCATION_HAND);
	const bool inStack = (pcard->location == LOCATION_DECK || pcard->location == LOCATION_EXTRA);
	const bool hovered = (g->dField.hovered_card == pcard);
	const bool isSpecial = isFront && pcard->code != 0 && (!inStack || pcard->is_moving) && CartaEspecial(pcard->code);

	float tiltMag = 0.f;
	float lxOff = 0.60f * std::sin(tSec * 0.55f + cardSeed);
	float lyOff = -0.42f + 0.28f * std::cos(tSec * 0.42f + cardSeed * 0.7f);
	if(inHand) {
		auto it = mano_holo.find(pcard);
		if(it != mano_holo.end()) {
			const float rx = it->second.rx;
			const float ry = it->second.ry;
			tiltMag = clamp01(std::sqrt(rx * rx + ry * ry) / (12.f * irr::core::PI / 180.f));
			lxOff = -ry * 3.8f;
			lyOff = -rx * 3.8f;
		} else {
			lxOff = 0.35f * std::sin(tSec * 0.70f + cardSeed);
			lyOff = -0.35f;
		}
	}

	const irr::core::vector3df lightPos = centro + tx * lxOff + ty * lyOff + n * (inHand ? 2.1f : 2.7f);
	irr::video::ITexture* foil = isSpecial ? ObtenerFoil((int)(pcard->code % 7u)) : nullptr;

	float holoInt = 0.f;
	if(isSpecial && foil) {
		if(inHand)
			holoInt = 0.28f + (hovered ? (0.14f + 0.16f * tiltMag) : 0.f);
		else
			holoInt = 0.26f + ((hovered || pcard->is_selected) ? 0.16f : 0.f) + (pcard->is_moving ? 0.12f : 0.f);
	}

	const float foilScale = clamp01((gGameConfig ? (float)gGameConfig->ultra_foil_intensity : 100.f) / 100.f);
	const auto pantalla = driver->getScreenSize();
	shaders::CardParams cp;
	cp.worldMat = M;
	cp.camPos = camPos;
	cp.lightPos = lightPos;
	cp.normal = n;
	cp.tangentX = tx;
	cp.tangentY = ty;
	cp.screenWidth = (float)pantalla.Width;
	cp.clipX0 = -1e9f;
	cp.clipX1 = 1e9f;
	cp.aspect = 1.0f / 0.70f;
	cp.alpha = alpha;
	cp.cornerRadius = 0.030f;
	cp.edgeSoftness = 0.012f;
	const bool solidCard = (alpha >= 0.95f);
	cp.alphaCutoff = solidCard ? 0.08f : 0.005f; // evita escribir profundidad en esquinas transparentes (Xyz/pilas) y mantiene suaves los fantasmas de ataque
	cp.holoIntensity = holoInt * foilScale;
	cp.parallaxDepth = (inHand ? 0.032f : 0.024f) * foilScale;
	cp.timePhase = isSpecial ? (tSec * 0.22f + cardSeed) : 0.f;
	cp.glareStrength = (isFront
		? (inHand ? (hovered ? 0.85f : 0.48f) : (hovered ? 0.72f : 0.40f))
		: (inStack && !pcard->is_moving ? 0.24f : (hovered ? 0.52f : 0.30f))) * (0.25f + 0.75f * foilScale);
	cp.fresnelStrength = (isFront ? (inHand ? 0.22f : 0.20f) : 0.15f) * foilScale;
	cp.bevelStrength = (isFront
		? (hovered ? 0.36f : (isSpecial ? 0.26f : 0.20f))
		: 0.16f) * (0.35f + 0.65f * foilScale);
	cp.foilTintMix = (isSpecial && foilScale > 0.001f) ? 0.80f : 0.f;
	cp.hoverBoost = hovered ? (inHand ? (0.45f + 0.55f * tiltMag) : 0.75f) : 0.f;

	shaders::SetCardParams(cp);
	auto mat = shaders::MakeCardMaterial(driver, tex, foil, true, solidCard, true);
	driver->setMaterial(mat);
	driver->drawVertexPrimitiveList(isFront ? matManager.vCardFront : matManager.vCardBack, 4, matManager.iRectangle, 2);
	return true;
}

} // namespace fino
} // namespace ygo

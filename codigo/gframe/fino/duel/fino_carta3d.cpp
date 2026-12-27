#include "../fino_internal.h"

namespace ygo {
namespace fino {

// EDOPro Fino: carta en 3D de verdad (se incluye dentro de namespace fino en fino_fx.cpp)
// Imitacion del HoloCard de React Bits: la carta se inclina con perspectiva real (la tarjeta grafica
// corrige la textura, asi no se deforma), con resorte, sombra, brillo de luz y, en las cartas fuertes,
// el foil "bursts" con arcoiris que cambia con la inclinacion.

namespace {
const float HOLO_TILT_MAX = 14.f * irr::core::PI / 180.f; // 14 grados como el componente
constexpr float HOLO_PERSPECTIVA = 1100.f / 320.f;              // distancia de la camara en anchos de carta
irr::video::ITexture* tFoil[7] = {};
// mismos 7 nombres que genera herramientas/hacer_foil.py
const char* FOILS[7] = { "bursts", "plano", "secreta", "diamantes", "destellos", "anillos", "estelar" };
bool foil_buscado = false;

} // namespace

float giro_carta = 0; // giro en el plano de la pantalla (cartas en defensa)
// recorte horizontal en pantalla (listas con barra): lo que sale de [x0, x1] se desvanece en unos pixeles
float recorte_x0 = -1e9f, recorte_x1 = 1e9f;

namespace {

struct Pose3D {
	float cx, cy, w, h, rx, ry;
};

void Resorte(float& x, float& v, float meta, float rigidez, float amort, float dt) {
	v += ((meta - x) * rigidez - v * amort) * dt;
	x += v * dt;
}

} // namespace

// avanza el resorte; dentro = raton encima, (px, py) = raton sobre la carta de 0 a 1
void AvanzarHolo(Holo& H, bool dentro, float px, float py, bool vaiven, float lift_max, float dt_ms, float giro) {
	float mx = 0, my = 0, lx = 0.36f, ly = 0.26f, lift = 1;
	if(dentro) {
		mx = (0.5f - py) * 2 * HOLO_TILT_MAX * giro;
		my = (px - 0.5f) * 2 * HOLO_TILT_MAX * giro;
		lx = px;
		ly = py;
		lift = lift_max;
	} else if(vaiven) {
		H.reloj += dt_ms / 1000.f;
		const float t = H.reloj;
		mx = std::sin(t * 0.7f) * HOLO_TILT_MAX * 0.28f;
		my = std::sin(t * 0.53f + 1.2f) * HOLO_TILT_MAX * 0.4f;
		lx = 0.5f + std::sin(t * 0.41f) * 0.42f;
		ly = 0.38f + std::sin(t * 0.33f + 0.6f) * 0.3f;
	}
	const float dt = std::min(1.f / 30, dt_ms / 1000.f);
	const int pasos = std::max(1, (int)std::ceil(dt / (1.f / 240)));
	const float h = dt / pasos;
	for(int i = 0; i < pasos; ++i) {
		Resorte(H.tx, H.vtx, mx, 150, 16, h);
		Resorte(H.ty, H.vty, my, 150, 16, h);
		Resorte(H.lx, H.vlx, lx, 220, 30, h);
		Resorte(H.ly, H.vly, ly, 220, 30, h);
		Resorte(H.lift, H.vlift, lift, 320, 30, h);
	}
}

namespace {

// punto de la carta (u, v de 0 a 1) en su propio espacio de camara local (punto de fuga centrado en la carta):
// x a la derecha, y hacia abajo, z hacia adentro. Evita la distorsion asimetrica en cartas cerca de los bordes.
irr::core::vector3df Punto3D(const Pose3D& P, float u, float v, float foco) {
	float x = (u - 0.5f) * P.w, y = (v - 0.5f) * P.h;
	if(giro_carta != 0) {
		const float cg = std::cos(giro_carta), sg = std::sin(giro_carta);
		const float xr = x * cg - y * sg, yr = x * sg + y * cg;
		x = xr;
		y = yr;
	}
	// rotacion rigida 3D: primero en Y (el lado del raton se hunde) y luego en X (arriba/abajo)
	const float cy = std::cos(P.ry), sy = std::sin(P.ry);
	const float x1 = x * cy, z1 = x * sy;
	const float cx = std::cos(P.rx), sx = std::sin(P.rx);
	const float y2 = y * cx + z1 * sx, z2 = z1 * cx - y * sx;
	return { x1, y2, foco + z2 };
}

void AsegurarFoils() {
	if(foil_buscado)
		return;
	foil_buscado = true;
	for(int k = 0; k < 7; ++k) {
		const std::string ruta = std::string("./textures/fino/foil_") + FOILS[k] + ".png";
		if(std::ifstream(ruta).good())
			tFoil[k] = mainGame->driver->getTexture(ruta.c_str());
	}
}

} // namespace

irr::video::ITexture* ObtenerFoil(int tipo_foil) {
	AsegurarFoils();
	irr::video::ITexture* foil = tFoil[((tipo_foil % 7) + 7) % 7];
	return foil ? foil : tFoil[0];
}

namespace {

// dibuja una malla de la carta con perspectiva real (solo fallback cuando el driver no soporta GLSL)
template<typename F>
void Malla3D(irr::video::ITexture* tex, const Pose3D& P, int nu, int nv, F color, bool sumar) {
	auto driver = mainGame->driver;
	const auto pantalla = driver->getScreenSize();
	const float W = (float)pantalla.Width, H = (float)pantalla.Height;
	const float foco = P.w * HOLO_PERSPECTIVA;
	const bool recortar = recorte_x0 > -1e8f;
	if(recortar)
		nu = std::max(nu, 40);
	std::vector<irr::video::S3DVertex> v;
	v.reserve((nu + 1) * (nv + 1));
	for(int j = 0; j <= nv; ++j)
		for(int i = 0; i <= nu; ++i) {
			const float u = (float)i / nu, w = (float)j / nv;
			const auto p = Punto3D(P, u, w, foco);
			irr::video::S3DVertex vx;
			vx.Pos = irr::core::vector3df(p.X, -p.Y, p.Z); // y hacia arriba para la camara
			vx.TCoords = irr::core::vector2df(u, w);
			vx.Color = color(u, w);
			if(recortar) {
				const float sx = P.cx + p.X * foco / p.Z;
				const float k = clamp01((sx - recorte_x0) / 4.f) * clamp01((recorte_x1 - sx) / 4.f);
				if(sumar)
					vx.Color = SColor(vx.Color.getAlpha(), (irr::u32)(vx.Color.getRed() * k), (irr::u32)(vx.Color.getGreen() * k), (irr::u32)(vx.Color.getBlue() * k));
				else
					vx.Color.setAlpha((irr::u32)(vx.Color.getAlpha() * k));
			}
			v.push_back(vx);
		}
	std::vector<irr::u16> ind;
	ind.reserve(nu * nv * 6);
	for(int j = 0; j < nv; ++j)
		for(int i = 0; i < nu; ++i) {
			const irr::u16 a = (irr::u16)(j * (nu + 1) + i), b = a + 1, c = (irr::u16)(a + nu + 1), d = c + 1;
			ind.insert(ind.end(), { a, b, c, d, c, b });
		}
	// proyeccion off-axis centrada en (P.cx, P.cy): perspectiva 100% simetrica sin importar la posicion en pantalla
	irr::core::matrix4 proy;
	proy.makeIdentity();
	const float lejos = 100000.f, cerca = 1.f;
	proy[0] = 2 * foco / W;
	proy[5] = 2 * foco / H;
	proy[8] = (2.f * P.cx / W) - 1.f;
	proy[9] = 1.f - (2.f * P.cy / H);
	proy[10] = lejos / (lejos - cerca);
	proy[11] = 1;
	proy[14] = -cerca * lejos / (lejos - cerca);
	proy[15] = 0;
	irr::video::SMaterial m;
	m.Lighting = false;
	m.ZBuffer = irr::video::ECFN_DISABLED;
#if IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9
	m.ZWriteEnable = irr::video::E_ZWRITE::EZW_OFF;
#else
	m.ZWriteEnable = false;
#endif
	m.BackfaceCulling = false;
	m.TextureLayer[0].Texture = tex;
	m.TextureLayer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].BilinearFilter = true;
	m.TextureLayer[0].TrilinearFilter = true;
	m.MaterialType = sumar ? irr::video::EMT_TRANSPARENT_ADD_COLOR : irr::video::EMT_TRANSPARENT_VERTEX_ALPHA;
	const irr::core::matrix4 viejaP = driver->getTransform(irr::video::ETS_PROJECTION);
	const irr::core::matrix4 viejaV = driver->getTransform(irr::video::ETS_VIEW);
	const irr::core::matrix4 viejaW = driver->getTransform(irr::video::ETS_WORLD);
	driver->setTransform(irr::video::ETS_PROJECTION, proy);
	driver->setTransform(irr::video::ETS_VIEW, irr::core::IdentityMatrix);
	driver->setTransform(irr::video::ETS_WORLD, irr::core::IdentityMatrix);
	driver->setMaterial(m);
	driver->drawIndexedTriangleList(v.data(), (irr::u32)v.size(), ind.data(), (irr::u32)(ind.size() / 3));
	driver->setTransform(irr::video::ETS_PROJECTION, viejaP);
	driver->setTransform(irr::video::ETS_VIEW, viejaV);
	driver->setTransform(irr::video::ETS_WORLD, viejaW);
}

// arcoiris del componente (usado solo en el fallback sin GLSL)
irr::core::vector3df Tono(float t) {
	t = std::fabs((t * 0.5f - std::floor(t * 0.5f)) * 2 - 1);
	auto Mezcla = [](irr::core::vector3df a, irr::core::vector3df b, float k) { return a + (b - a) * k; };
	auto SS = [](float a, float b, float x) { const float k = clamp01((x - a) / (b - a)); return k * k * (3 - 2 * k); };
	irr::core::vector3df c = Mezcla({ 0.1f, 0.25f, 1 }, { 0, 0.85f, 1 }, SS(0, 0.25f, t));
	c = Mezcla(c, { 0.25f, 1, 0.2f }, SS(0.25f, 0.45f, t));
	c = Mezcla(c, { 1, 0.92f, 0.05f }, SS(0.45f, 0.65f, t));
	c = Mezcla(c, { 1, 0.45f, 0.05f }, SS(0.65f, 0.85f, t));
	return Mezcla(c, { 0.95f, 0.12f, 0.3f }, SS(0.85f, 1, t));
}

SColor ColorV(const irr::core::vector3df& c, float k) {
	auto B = [&](float x) { return (irr::u32)std::max(0.f, std::min(255.f, x * k * 255)); };
	return SColor(255, B(c.X), B(c.Y), B(c.Z));
}

} // namespace

// carta completa: sombra, cara, foil (si holo) y brillo de la luz. alfa = 0..1
void DibujarCarta3D(irr::video::ITexture* tex, const Holo& H, float cx, float cy, float w, float h, bool holo, float alfa, bool sombra, int tipo_foil) {
	if(!tex || alfa <= 0.001f)
		return;
	auto* driver = mainGame->driver;
	const bool enable3D = !gGameConfig || gGameConfig->ultra_card_3d;
	const float foilScale = enable3D
		? clamp01((gGameConfig ? (float)gGameConfig->ultra_foil_intensity : 100.f) / 100.f)
		: 0.f;
	const float effTx = enable3D ? H.tx : 0.f;
	const float effTy = enable3D ? H.ty : 0.f;
	const float effLift = enable3D ? H.lift : 1.f;
	const Pose3D P{ cx, cy, w * effLift, h * effLift, effTx, effTy };
	const float foco = P.w * HOLO_PERSPECTIVA;
	if(sombra) {
		// sombra suave que sigue la inclinacion
		Brillo({ cx - effTy / HOLO_TILT_MAX * 10.f * (w / 320.f) * 7, cy + h * 0.06f + effTx / HOLO_TILT_MAX * 10.f * (w / 320.f) * 7 },
			   h * 1.05f * (0.9f + (effLift - 1) * 1.5f), escala(SColor(255, 0, 0, 0), 0.5f * alfa));
	}
	irr::video::ITexture* foil = (enable3D && foilScale > 0.001f) ? ObtenerFoil(tipo_foil) : nullptr;
	const float inclinada = [&] {
		const float l = std::sqrt(std::sin(effTx) * std::sin(effTx) + std::sin(effTy) * std::sin(effTy));
		const float k = clamp01((l - 0.004f) / (0.07f - 0.004f)); // con poca inclinacion ya despierta
		return k * k * (3 - 2 * k);
	}();
	const float despierto = 0.5f + 0.5f * inclinada; // el foil siempre se ve; al inclinar brilla mas

	// Ruta principal en GPU: 1 solo quad (4 vertices) en 1 pasada con shader GLSL por pixel
	if(shaders::EnsureCardShader(driver)) {
		const auto pantalla = driver->getScreenSize();
		const float W = (float)pantalla.Width, Hscr = (float)pantalla.Height;
		if(W <= 1.f || Hscr <= 1.f)
			return;

		auto A3DCam = [](const irr::core::vector3df& p) {
			return irr::core::vector3df(p.X, -p.Y, p.Z); // y hacia arriba para la camara
		};

		irr::video::S3DVertex qv[4];
		const float us[4] = { 0.f, 1.f, 0.f, 1.f };
		const float vs[4] = { 0.f, 0.f, 1.f, 1.f };
		for(int k = 0; k < 4; ++k) {
			qv[k].Pos = A3DCam(Punto3D(P, us[k], vs[k], foco));
			qv[k].TCoords = irr::core::vector2df(us[k], vs[k]);
			qv[k].Color = SColor(255, 255, 255, 255);
		}
		static const irr::u16 qidx[6] = { 0, 1, 2, 2, 1, 3 };

		const irr::core::vector3df centro = A3DCam(Punto3D(P, 0.5f, 0.5f, foco));
		irr::core::vector3df tx = A3DCam(Punto3D(P, 1.f, 0.5f, foco)) - centro;
		irr::core::vector3df ty = A3DCam(Punto3D(P, 0.5f, 1.f, foco)) - centro;
		tx.normalize();
		ty.normalize();
		irr::core::vector3df n = tx.crossProduct(ty);
		n.normalize();

		const float aspect = P.h / std::max(P.w, 1.f);
		const irr::core::vector3df lampara =
			centro
			+ tx * ((H.lx - 0.5f) * 1.1f * P.w)
			+ ty * ((H.ly - 0.5f) * 1.1f * P.w * aspect)
			+ n * (0.9f * P.w);

		irr::core::matrix4 proy;
		proy.makeIdentity();
		const float lejos = 100000.f, cerca = 1.f;
		proy[0] = 2.f * foco / W;
		proy[5] = 2.f * foco / Hscr;
		proy[8] = (2.f * P.cx / W) - 1.f;
		proy[9] = 1.f - (2.f * P.cy / Hscr);
		proy[10] = lejos / (lejos - cerca);
		proy[11] = 1.f;
		proy[14] = -cerca * lejos / (lejos - cerca);
		proy[15] = 0.f;

		shaders::CardParams cp;
		cp.worldMat.makeIdentity();
		cp.camPos = irr::core::vector3df(0.f, 0.f, 0.f);
		cp.lightPos = lampara;
		cp.normal = n;
		cp.tangentX = tx;
		cp.tangentY = ty;
		cp.screenWidth = W;
		cp.clipX0 = recorte_x0;
		cp.clipX1 = recorte_x1;
		cp.aspect = aspect;
		cp.alpha = alfa;
		cp.cornerRadius = 0.030f;
		cp.edgeSoftness = 1.35f / std::max(P.w, 24.f);
		cp.alphaCutoff = 0.f;
		cp.holoIntensity = (holo && foil) ? (0.48f * despierto * foilScale) : 0.f;
		cp.parallaxDepth = 0.034f * foilScale;
		cp.timePhase = 0.f;
		cp.glareStrength = enable3D ? (0.25f + 0.75f * foilScale) : 0.f;
		cp.fresnelStrength = 0.24f * foilScale;
		cp.bevelStrength = enable3D ? ((holo ? 0.36f : 0.22f) * (0.35f + 0.65f * foilScale)) : 0.f;
		cp.foilTintMix = (holo && foilScale > 0.001f) ? 0.85f : 0.f;
		cp.hoverBoost = enable3D ? clamp01((effLift - 1.f) / 0.04f) : 0.f;

		shaders::SetCardParams(cp);
		auto mat = shaders::MakeCardMaterial(driver, tex, holo ? foil : nullptr, false, false, false);

		const irr::core::matrix4 viejaP = driver->getTransform(irr::video::ETS_PROJECTION);
		const irr::core::matrix4 viejaV = driver->getTransform(irr::video::ETS_VIEW);
		const irr::core::matrix4 viejaW = driver->getTransform(irr::video::ETS_WORLD);
		driver->setTransform(irr::video::ETS_PROJECTION, proy);
		driver->setTransform(irr::video::ETS_VIEW, irr::core::IdentityMatrix);
		driver->setTransform(irr::video::ETS_WORLD, irr::core::IdentityMatrix);
		driver->setMaterial(mat);
		driver->drawIndexedTriangleList(qv, 4, qidx, 2);
		driver->setTransform(irr::video::ETS_PROJECTION, viejaP);
		driver->setTransform(irr::video::ETS_VIEW, viejaV);
		driver->setTransform(irr::video::ETS_WORLD, viejaW);
		return;
	}

	// Fallback sin GLSL (drivers antiguos / software)
	const irr::u32 A = (irr::u32)(255 * alfa);
	Malla3D(tex, P, 1, 1, [&](float, float) { return SColor(A, 255, 255, 255); }, false);
	const float aspect = P.h / P.w;
	auto Luz = [&](float u, float v, float& sheen, float& shine, float& sx, float& sy) {
		const auto p = Punto3D(P, u, v, foco);
		const auto c = Punto3D(P, 0.5f, 0.5f, foco);
		const auto ex = Punto3D(P, 1, 0.5f, foco) - c, ey = Punto3D(P, 0.5f, 1, foco) - c;
		irr::core::vector3df tx = ex, ty = ey;
		tx.normalize();
		ty.normalize();
		irr::core::vector3df n = ty.crossProduct(tx); // hacia la camara
		n.normalize();
		irr::core::vector3df vista = -p;
		vista.normalize();
		const irr::core::vector3df lampara = c + tx * ((H.lx - 0.5f) * 1.1f * P.w) + ty * ((H.ly - 0.5f) * 1.1f * P.w * aspect) + n * (0.9f * P.w);
		irr::core::vector3df luz = lampara - p;
		luz.normalize();
		irr::core::vector3df medio = luz + vista;
		medio.normalize();
		const float hz = std::max(0.f, medio.dotProduct(n));
		sheen = std::pow(hz, 10.f);
		shine = std::pow(hz, 80.f);
		const irr::core::vector3df barrido = luz + vista;
		sx = barrido.dotProduct(tx);
		sy = barrido.dotProduct(ty);
	};
	if(holo && foil) {
		Malla3D(foil, P, 14, 20, [&](float u, float v) {
			float sheen, shine, sx, sy;
			Luz(u, v, sheen, shine, sx, sy);
			const float fase = (sx * 0.8f + sy * 0.6f) * 1.9f + (u * 0.25f + v * aspect * 0.25f);
			return ColorV(Tono(fase) * (1.15f + 0.3f * sheen), 0.85f * 0.85f * 0.65f * despierto * alfa);
		}, true);
	}
	Malla3D(tBlanco, P, 14, 20, [&](float u, float v) {
		float sheen, shine, sx, sy;
		Luz(u, v, sheen, shine, sx, sy);
		const float g = (sheen * 0.07f + shine * 0.3f) * 0.5f * 2.2f * alfa;
		return ColorV({ 1, 1, 1 }, g);
	}, true);
}

} // namespace fino
} // namespace ygo

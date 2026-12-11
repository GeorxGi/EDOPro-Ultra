// EDOPro Fino: carta en 3D de verdad (se incluye dentro de namespace fino en fino_fx.cpp)
// Imitacion del HoloCard de React Bits: la carta se inclina con perspectiva real (la tarjeta grafica
// corrige la textura, asi no se deforma), con resorte, sombra, brillo de luz y, en las cartas fuertes,
// el foil "bursts" con arcoiris que cambia con la inclinacion.

namespace {
constexpr float HOLO_TILT_MAX = 14.f * irr::core::PI / 180.f; // 14 grados como el componente
constexpr float HOLO_PERSPECTIVA = 1100.f / 320.f;              // distancia de la camara en anchos de carta
irr::video::ITexture* tFoil[7] = {};
// mismos 7 nombres que genera herramientas/hacer_foil.py
const char* FOILS[7] = { "bursts", "plano", "secreta", "diamantes", "destellos", "anillos", "estelar" };
bool foil_buscado = false;

struct Holo {
	float tx = 0, ty = 0, vtx = 0, vty = 0;           // inclinacion (radianes) y su velocidad
	float lx = 0.36f, ly = 0.26f, vlx = 0, vly = 0;    // luz sobre la carta (0..1)
	float lift = 1, vlift = 0;                         // escala al pasar el raton
	float reloj = 0;                                   // para el vaiven cuando nadie la toca
};

float giro_carta = 0; // giro en el plano de la pantalla (cartas en defensa)
// recorte horizontal en pantalla (listas con barra): lo que sale de [x0, x1] se desvanece en unos pixeles
float recorte_x0 = -1e9f, recorte_x1 = 1e9f;

struct Pose3D {
	float cx, cy, w, h, rx, ry;
};

void Resorte(float& x, float& v, float meta, float rigidez, float amort, float dt) {
	v += ((meta - x) * rigidez - v * amort) * dt;
	x += v * dt;
}

// avanza el resorte; dentro = raton encima, (px, py) = raton sobre la carta de 0 a 1
void AvanzarHolo(Holo& H, bool dentro, float px, float py, bool vaiven, float lift_max, float dt_ms, float giro = 1.f) {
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

// punto de la carta (u, v de 0 a 1) en el espacio de la camara: x a la derecha, y hacia abajo, z hacia adentro
irr::core::vector3df Punto3D(const Pose3D& P, float u, float v, float foco) {
	const auto pantalla = mainGame->driver->getScreenSize();
	float x = (u - 0.5f) * P.w, y = (v - 0.5f) * P.h, z = 0;
	if(giro_carta != 0) {
		const float cg = std::cos(giro_carta), sg = std::sin(giro_carta);
		const float xr = x * cg - y * sg, yr = x * sg + y * cg;
		x = xr;
		y = yr;
	}
	// giro en Y (el lado del raton se hunde) y luego en X (arriba se aleja si el raton esta arriba)
	const float cy = std::cos(P.ry), sy = std::sin(P.ry);
	float x1 = x * cy, z1 = x * sy;
	const float cx = std::cos(P.rx), sx = std::sin(P.rx);
	float y2 = y * cx, z2 = z1 - y * sx;
	(void)z;
	return { P.cx - pantalla.Width / 2.f + x1, P.cy - pantalla.Height / 2.f + y2, foco + z2 };
}

vector2df Proyectar(const irr::core::vector3df& p, float foco) {
	const auto pantalla = mainGame->driver->getScreenSize();
	return { pantalla.Width / 2.f + p.X * foco / p.Z, pantalla.Height / 2.f + p.Y * foco / p.Z };
}

// dibuja una malla de la carta con perspectiva real; color(u, v) da el color de cada vertice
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
				const float sx = W / 2 + p.X * foco / p.Z;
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
	// proyeccion: un pixel de la pantalla por unidad a la distancia "foco" (la carta queda del tamano pedido)
	irr::core::matrix4 proy;
	proy.makeIdentity();
	const float lejos = 100000.f, cerca = 1.f;
	proy[0] = 2 * foco / W;
	proy[5] = 2 * foco / H;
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

// arcoiris del componente (azul, celeste, verde, amarillo, naranja, rosado)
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

// carta completa: sombra, cara, foil (si holo) y brillo de la luz. alfa = 0..1
void DibujarCarta3D(irr::video::ITexture* tex, const Holo& H, float cx, float cy, float w, float h, bool holo, float alfa, bool sombra = true, int tipo_foil = 0) {
	if(!tex)
		return;
	if(!foil_buscado) {
		foil_buscado = true;
		for(int k = 0; k < 7; ++k) {
			const std::string ruta = std::string("./textures/fino/foil_") + FOILS[k] + ".png";
			if(std::ifstream(ruta).good())
				tFoil[k] = mainGame->driver->getTexture(ruta.c_str());
		}
	}
	const Pose3D P{ cx, cy, w * H.lift, h * H.lift, H.tx, H.ty };
	const float foco = P.w * HOLO_PERSPECTIVA;
	if(sombra) {
		// sombra suave que sigue la inclinacion
		Brillo({ cx - H.ty / HOLO_TILT_MAX * 10.f * (w / 320.f) * 7, cy + h * 0.06f + H.tx / HOLO_TILT_MAX * 10.f * (w / 320.f) * 7 },
			   h * 1.05f * (0.9f + (H.lift - 1) * 1.5f), escala(SColor(255, 0, 0, 0), 0.5f * alfa));
	}
	const irr::u32 A = (irr::u32)(255 * alfa);
	Malla3D(tex, P, 1, 1, [&](float, float) { return SColor(A, 255, 255, 255); }, false);
	// luz: lampara delante de la carta, del lado del raton; halfway por vertice (como el shader)
	const auto pantalla = mainGame->driver->getScreenSize();
	(void)pantalla;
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
	const float inclinada = [&] {
		const float l = std::sqrt(std::sin(H.tx) * std::sin(H.tx) + std::sin(H.ty) * std::sin(H.ty));
		const float k = clamp01((l - 0.004f) / (0.07f - 0.004f)); // con poca inclinacion ya despierta
		return k * k * (3 - 2 * k);
	}();
	const float despierto = 0.5f + 0.5f * inclinada; // el foil siempre se ve; al inclinar brilla mas
	irr::video::ITexture* foil = tFoil[((tipo_foil % 7) + 7) % 7];
	if(!foil)
		foil = tFoil[0];
	if(holo && foil) {
		// foil: el patron en gris por el arcoiris que cambia con la luz y la inclinacion
		Malla3D(foil, P, 14, 20, [&](float u, float v) {
			float sheen, shine, sx, sy;
			Luz(u, v, sheen, shine, sx, sy);
			const float fase = (sx * 0.8f + sy * 0.6f) * 1.9f + (u * 0.25f + v * aspect * 0.25f);
			return ColorV(Tono(fase) * (1.15f + 0.3f * sheen), 0.85f * 0.85f * 0.65f * despierto * alfa); // 35% menos (pedido del usuario)
		}, true);
	}
	// brillo de la luz (glare)
	Malla3D(tBlanco, P, 14, 20, [&](float u, float v) {
		float sheen, shine, sx, sy;
		Luz(u, v, sheen, shine, sx, sy);
		const float g = (sheen * 0.07f + shine * 0.3f) * 0.5f * 2.2f * alfa;
		return ColorV({ 1, 1, 1 }, g);
	}, true);
}
} // namespace

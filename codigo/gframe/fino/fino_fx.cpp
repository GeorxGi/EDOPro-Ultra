// EDOPro Fino: invocacion animada (presentacion grande, caida con peso, impacto con particulas).
// Solo dibuja: no cambia reglas, mensajes ni nada que vaya al servidor.
#include "fino_internal.h"

namespace ygo {
namespace fino {
namespace {

// ---------- tiempos (ms) ----------
constexpr float CHICA_IMPACTO = 0.f;
constexpr float CHICA_FIN = 700.f;

struct Particula {
	vector2df pos, vel;
	float vida, vida_max, tam, gravedad;
	SColor color;
	bool raya; // se estira en la direccion del movimiento
};

struct Estado {
	bool activo = false;
	bool grande = false;
	bool explota = false; // aterriza con explosion (Extra Deck, Ritual o 3000+)
	bool extra = false;   // Extra Deck / Ritual: el tablero tiembla
	int mecanica = 0;     // 0=Boss Oro, 1=Fusion, 2=Sincro, 3=Xyz, 4=Link, 5=Ritual
	Summon tipo = Summon::NORMAL;
	ClientCard* carta = nullptr;
	uint32_t code = 0;
	float t = 0;
	bool impacto_hecho = false;
	float t_impacto = 0; // momento real del golpe
	bool oculta = false;
	vector2df impacto_centro;
	irr::core::vector3df impacto_mundo{ FIELD_X, 0.f, 0.f };
	float impacto_tam = 0; // alto de la carta en pantalla al caer
	SColor tinte{ 255, 255, 208, 86 };
	// sacudida de camara
	float sacudida = 0, sacudida_dur = 0, sacudida_fuerza = 0;
	bool camara_guardada = false;
	irr::core::vector3df cam_pos, cam_obj, cam_arriba;
	std::vector<Particula> particulas;
	float emitir = 0;
} E;

irr::video::ITexture* tLado = nullptr;   // canto metalico del tablero
irr::video::ITexture* tCartaHD = nullptr;
uint32_t codigoHD = 0;
std::mt19937 rng{ 1234 };
} // namespace

float azar(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

irr::video::ITexture* CrearTextura(irr::video::IVideoDriver* driver, const char* nombre, int w, int h, float (*f)(float, float)) {
	auto img = driver->createImage(irr::video::ECF_A8R8G8B8, irr::core::dimension2du(w, h));
	for(int y = 0; y < h; ++y)
		for(int x = 0; x < w; ++x) {
			float v = clamp01(f((x + 0.5f) / w * 2 - 1, (y + 0.5f) / h * 2 - 1));
			auto c = (irr::u32)(v * 255);
			img->setPixel(x, y, SColor(c, c, c, c));
		}
	auto tex = driver->addTexture(nombre, img);
	img->drop();
	return tex;
}

irr::video::ITexture* tBrillo = nullptr; // punto de luz suave
irr::video::ITexture* tAnillo = nullptr; // aro de luz
irr::video::ITexture* tRayo = nullptr;   // haz vertical
irr::video::ITexture* tBlanco = nullptr;

void IniciarTexturas() {
	if(tBrillo)
		return;
	auto driver = mainGame->driver;
	tBrillo = CrearTextura(driver, "fino_brillo", 128, 128, [](float x, float y) {
		float r = std::sqrt(x * x + y * y);
		float v = clamp01(1 - r);
		return v * v * v;
	});
	tAnillo = CrearTextura(driver, "fino_anillo", 256, 256, [](float x, float y) {
		float r = std::sqrt(x * x + y * y);
		float d = (r - 0.82f) / 0.07f;
		return std::exp(-d * d) + 0.25f * std::exp(-std::pow((r - 0.7f) / 0.2f, 2.f)) * (r < 0.95f);
	});
	tBlanco = CrearTextura(driver, "fino_blanco", 4, 4, [](float, float) { return 1.f; });
	// haz simetrico: fuerte en el centro, se apaga suave hacia ambas puntas (sin cortes)
	tRayo = CrearTextura(driver, "fino_rayo", 64, 512, [](float x, float y) {
		float ancho = std::exp(-x * x * 10.f) * clamp01(1 - std::fabs(x));
		float largo = std::exp(-y * y * 3.2f) * clamp01(1 - std::fabs(y));
		return ancho * largo;
	});
	// canto del tablero: filo brillante arriba, metal oscuro con reflejos abajo
	tLado = CrearTextura(driver, "fino_lado", 256, 64, [](float x, float y) {
		float t = (y + 1) / 2; // 0 arriba, 1 abajo
		float filo = std::exp(-std::pow(t / 0.06f, 2.f));
		float neon = std::exp(-std::pow((t - 0.14f) / 0.025f, 2.f)) * 0.9f;
		float metal = 0.38f - 0.22f * t + 0.05f * std::sin(x * 40.f) * (1 - t);
		return clamp01(filo + neon + metal);
	});
}

bool alfa_textura = false; // true: usar la transparencia de la textura (iconos)
// Dibuja un cuadrilatero texturizado en coordenadas de pantalla (0=sup-izq, 1=sup-der, 2=inf-izq, 3=inf-der).
void Quad4(irr::video::ITexture* tex, const vector2df c[4], const SColor col[4], bool sumar, irr::core::rectf uv) {
	auto driver = mainGame->driver;
	const auto pantalla = driver->getScreenSize();
	irr::video::S3DVertex v[4];
	const vector2df uvs[4] = { uv.UpperLeftCorner, { uv.LowerRightCorner.X, uv.UpperLeftCorner.Y },
							   { uv.UpperLeftCorner.X, uv.LowerRightCorner.Y }, uv.LowerRightCorner };
	for(int i = 0; i < 4; ++i) {
		v[i].Pos = irr::core::vector3df((c[i].X / pantalla.Width - 0.5f) * 2.f, (c[i].Y / pantalla.Height - 0.5f) * -2.f, 0.5f);
		v[i].TCoords = uvs[i];
		v[i].Color = col[i];
	}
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
	m.MaterialType = sumar ? irr::video::EMT_TRANSPARENT_ADD_COLOR : irr::video::EMT_TRANSPARENT_VERTEX_ALPHA;
	if(alfa_textura && !sumar) {
		m.MaterialType = irr::video::EMT_ONETEXTURE_BLEND;
		m.MaterialTypeParam = irr::video::pack_textureBlendFunc(irr::video::EBF_SRC_ALPHA, irr::video::EBF_ONE_MINUS_SRC_ALPHA,
			irr::video::EMFN_MODULATE_1X, irr::video::EAS_TEXTURE | irr::video::EAS_VERTEX_COLOR);
	}
	const irr::core::matrix4 viejaP = driver->getTransform(irr::video::ETS_PROJECTION);
	const irr::core::matrix4 viejaV = driver->getTransform(irr::video::ETS_VIEW);
	const irr::core::matrix4 viejaW = driver->getTransform(irr::video::ETS_WORLD);
	driver->setTransform(irr::video::ETS_PROJECTION, irr::core::IdentityMatrix);
	driver->setTransform(irr::video::ETS_VIEW, irr::core::IdentityMatrix);
	driver->setTransform(irr::video::ETS_WORLD, irr::core::IdentityMatrix);
	driver->setMaterial(m);
	const irr::u16 ind[6] = { 0, 1, 2, 3, 2, 1 };
	driver->drawIndexedTriangleList(v, 4, ind, 2);
	driver->setTransform(irr::video::ETS_PROJECTION, viejaP);
	driver->setTransform(irr::video::ETS_VIEW, viejaV);
	driver->setTransform(irr::video::ETS_WORLD, viejaW);
}

void Quad(irr::video::ITexture* tex, const vector2df c[4], SColor color, bool sumar) {
	const SColor col[4] = { color, color, color, color };
	Quad4(tex, c, col, sumar);
}

// Rectangulo rotado alrededor de su centro.
void QuadRotado(irr::video::ITexture* tex, vector2df centro, float w, float h, float ang, SColor color, bool sumar) {
	const float cs = std::cos(ang), sn = std::sin(ang);
	const vector2df loc[4] = { { -w / 2, -h / 2 }, { w / 2, -h / 2 }, { -w / 2, h / 2 }, { w / 2, h / 2 } };
	vector2df c[4];
	for(int i = 0; i < 4; ++i)
		c[i] = vector2df( centro.X + loc[i].X * cs - loc[i].Y * sn, centro.Y + loc[i].X * sn + loc[i].Y * cs );
	Quad(tex, c, color, sumar);
}

void Brillo(vector2df centro, float tam, SColor color) {
	QuadRotado(tBrillo, centro, tam, tam, 0, color, true);
}

// Esquinas de la carta del campo proyectadas en pantalla.
bool EsquinasCampo(const ClientCard* pcard, vector2df out[4]) {
	auto cm = mainGame->device->getSceneManager()->getSceneCollisionManager();
	const auto& vf = matManager.vCardFront;
	for(int i = 0; i < 4; ++i) {
		irr::core::vector3df p = vf[i].Pos;
		pcard->mTransform.transformVect(p);
		auto s = cm->getScreenCoordinatesFrom3DPosition(p, mainGame->camera);
		if(s.X == -1000 && s.Y == -1000)
			return false;
		out[i] = vector2df( (float)s.X, (float)s.Y );
	}
	return true;
}

namespace {
// Rectangulo de color con degradado horizontal (izq, centro, der).
void Rect3(float x0, float y0, float x1, float y1, SColor izq, SColor medio) {
	const float xm = (x0 + x1) / 2;
	const vector2df a[4] = { { x0, y0 }, { xm, y0 }, { x0, y1 }, { xm, y1 } };
	const SColor ca[4] = { izq, medio, izq, medio };
	Quad4(tBlanco, a, ca, false);
	const vector2df b[4] = { { xm, y0 }, { x1, y0 }, { xm, y1 }, { x1, y1 } };
	const SColor cb[4] = { medio, izq, medio, izq };
	Quad4(tBlanco, b, cb, false);
}

void EsquinasRect(vector2df centro, float w, float h, float ang, float inclinar, vector2df out[4]) {
	// inclinar: simula un giro 3D (un lado se achica)
	const float cs = std::cos(ang), sn = std::sin(ang);
	const vector2df loc[4] = { { -w / 2 * (1 - inclinar), -h / 2 * (1 - std::fabs(inclinar) * 0.3f) },
							   { w / 2 * (1 + inclinar), -h / 2 },
							   { -w / 2 * (1 - inclinar), h / 2 * (1 - std::fabs(inclinar) * 0.3f) },
							   { w / 2 * (1 + inclinar), h / 2 } };
	for(int i = 0; i < 4; ++i)
		out[i] = vector2df( centro.X + loc[i].X * cs - loc[i].Y * sn, centro.Y + loc[i].X * sn + loc[i].Y * cs );
}

} // namespace

void Sacudir(float fuerza, float dur) {
	E.sacudida = 0;
	E.sacudida_dur = dur;
	E.sacudida_fuerza = fuerza;
}

void AgregarParticula(vector2df pos, vector2df vel, float vida, float tam, float gravedad, SColor color, bool raya) {
	Particula p;
	p.pos = pos;
	p.vel = vel;
	p.vida = p.vida_max = vida;
	p.tam = tam;
	p.gravedad = gravedad;
	p.color = color;
	p.raya = raya;
	E.particulas.push_back(p);
}

void Impacto(vector2df centro, float alto) {
	E.impacto_hecho = true;
	E.t_impacto = E.t;
	E.oculta = false;
	E.impacto_centro = centro;
	E.impacto_tam = alto;
	// sonido del aterrizaje (aparte del de la invocacion) para que pegue mas
	SonidoMomento(E.explota ? "aterrizar" : "aterrizar_normal");
	const int n = E.grande ? 46 : 18;
	for(int i = 0; i < n; ++i) {
		const float ang = azar(0, irr::core::PI * 2);
		const float vel = azar(0.25f, E.grande ? 1.15f : 0.7f) * alto / 100.f; // px por ms
		Particula p;
		p.pos = centro + vector2df(std::cos(ang), std::sin(ang) * 0.6f) * alto * 0.25f;
		p.vel = vector2df(std::cos(ang), std::sin(ang) * 0.6f) * vel;
		p.vida = p.vida_max = azar(380, E.grande ? 900 : 550);
		p.tam = azar(0.05f, 0.11f) * alto;
		p.gravedad = 0.0009f * alto / 100.f;
		p.color = (i % 3) ? E.tinte : SColor(255, 255, 255, 235);
		p.raya = (i % 2) == 0;
		E.particulas.push_back(p);
	}
	if(E.extra)
		Sacudir(0.42f, 750.f);
	if((E.grande || E.extra) && (!gGameConfig || gGameConfig->ultra_duel_vfx) && mainGame && mainGame->driver) {
		const auto scr = mainGame->driver->getScreenSize();
		if(scr.Width > 0 && scr.Height > 0) {
			shaders::TriggerShockwave(
				centro.X / (float)scr.Width,
				centro.Y / (float)scr.Height,
				E.extra ? 0.62f : 0.50f,
				E.extra ? 0.88f : 0.68f,
				E.extra ? 0.044f : 0.032f,
				E.tinte);
		}
	}
}

namespace {

void EmitirMotas(vector2df centro, float w, float h, float dt) {
	E.emitir += dt;
	while(E.emitir > 22.f) {
		E.emitir -= 22.f;
		Particula p;
		p.pos = vector2df( centro.X + azar(-w * 0.75f, w * 0.75f), centro.Y + azar(-h * 0.1f, h * 0.6f) );
		p.vel = vector2df( azar(-0.01f, 0.01f), -azar(0.05f, 0.16f) );
		p.vida = p.vida_max = azar(600, 1200);
		p.tam = azar(6, 16);
		p.gravedad = 0;
		p.color = E.tinte;
		p.raya = false;
		E.particulas.push_back(p);
	}
}

void DibujarParticulas(float dt) {
	for(auto& p : E.particulas) {
		p.vida -= dt;
		p.vel.Y += p.gravedad * dt;
		p.vel *= std::pow(0.996f, dt);
		p.pos += p.vel * dt;
		const float f = clamp01(p.vida / p.vida_max);
		const SColor c = escala(p.color, f);
		if(p.raya) {
			const float largo = p.tam * 1.2f + p.vel.getLength() * 70.f;
			const float ang = std::atan2(p.vel.Y, p.vel.X) + irr::core::PI / 2;
			QuadRotado(tBrillo, p.pos, p.tam * 0.45f, largo, ang, c, true);
		} else
			Brillo(p.pos, p.tam * (0.6f + 0.4f * f), c);
	}
	E.particulas.erase(std::remove_if(E.particulas.begin(), E.particulas.end(), [](const Particula& p) { return p.vida <= 0; }),
					   E.particulas.end());
}

irr::gui::CGUITTFont* fNombre = nullptr;
irr::gui::CGUITTFont* fStats = nullptr;
void Fuentes(float H) {
	if(fNombre)
		return;
	auto tf = gGameConfig->textfont;
	tf.size = (uint8_t)std::min(std::max(H * 0.04f, 14.f), 80.f);
	fNombre = irr::gui::CGUITTFont::createTTFont(mainGame->env, tf, gGameConfig->fallbackFonts);
	tf.size = (uint8_t)std::min(std::max(H * 0.024f, 11.f), 48.f);
	fStats = irr::gui::CGUITTFont::createTTFont(mainGame->env, tf, gGameConfig->fallbackFonts);
	if(!fNombre) fNombre = mainGame->textFont;
	if(!fStats) fStats = mainGame->textFont;
}

const wchar_t* EtiquetaMecanicaInvocacion(int mec) {
	switch(mec) {
	case 1: return Tr(L"FUSION SUMMON", L"INVOCACIÓN POR FUSIÓN");
	case 2: return Tr(L"SYNCHRO SUMMON", L"INVOCACIÓN POR SINCRONÍA");
	case 3: return Tr(L"XYZ SUMMON", L"INVOCACIÓN XYZ");
	case 4: return Tr(L"LINK SUMMON", L"INVOCACIÓN POR ENLACE");
	case 5: return Tr(L"RITUAL SUMMON", L"INVOCACIÓN DE RITUAL");
	default: return Tr(L"BOSS SUMMON", L"INVOCACIÓN JEFE");
	}
}

void DibujarFranja(vector2df centro, float ancho, float alto, float aparecer) {
	Fuentes(mainGame->driver->getScreenSize().Height);
	const auto* datos = gDataManager->GetCardData(E.code);
	const float a = clamp01(aparecer);
	if(a <= 0)
		return;
	const int x0 = (int)(centro.X - ancho / 2 * easeOutCubic(a)), x1 = (int)(centro.X + ancho / 2 * easeOutCubic(a));
	const int y0 = (int)(centro.Y - alto / 2), y1 = (int)(centro.Y + alto / 2);
	const SColor cBar(0, E.tinte.getRed(), E.tinte.getGreen(), E.tinte.getBlue());
	const SColor cBarMid((irr::u32)(255 * a), E.tinte.getRed(), E.tinte.getGreen(), E.tinte.getBlue());
	Rect3((float)x0, (float)y0, (float)x1, (float)y1, SColor(0, 10, 14, 28), SColor((irr::u32)(218 * a), 10, 14, 28));
	Rect3((float)x0, (float)y0, (float)x1, y0 + 2.f, cBar, cBarMid);
	Rect3((float)x0, y1 - 2.f, (float)x1, (float)y1, cBar, cBarMid);
	if(a < 0.55f)
		return;
	const float ta = clamp01((a - 0.55f) / 0.45f);
	// Etiqueta luminosa de la mecanica (Fusion / Sincro / Xyz / Link / Ritual / Jefe)
	if(fMini) {
		const std::wstring mecTxt = EtiquetaMecanicaInvocacion(E.mecanica);
		const irr::core::recti rMec(x0, y0 + (int)(alto * 0.04f), x1, y0 + (int)(alto * 0.25f));
		Texto(fMini, mecTxt, rMec, escala(E.tinte, ta), true);
	}
	const auto nombre = gDataManager->GetName(E.code);
	irr::core::stringw txt(nombre.data(), (irr::u32)nombre.size());
	const irr::core::recti rNombre(x0, y0 + (int)(alto * 0.26f), x1, y0 + (int)(alto * 0.64f));
	const irr::core::recti rSombra = rNombre + irr::core::vector2di(2, 2);
	fNombre->draw(txt, rSombra, SColor((irr::u32)(210 * ta), 0, 0, 0), true, true);
	fNombre->draw(txt, rNombre, SColor((irr::u32)(255 * ta), 255, 248, 232), true, true);
	if(!datos)
		return;
	// estrellas / rango / link
	const bool link = datos->type & TYPE_LINK;
	const int nivel = link ? 0 : (int)(datos->level & 0xff);
	const float paso = alto * 0.16f;
	for(int i = 0; i < nivel && i < 13; ++i) {
		const vector2df p{ centro.X + (i - (nivel - 1) / 2.f) * paso, y0 + alto * 0.69f };
		const SColor c = (datos->type & TYPE_XYZ) ? SColor(255, 255, 206, 86) : ((datos->type & TYPE_SYNCHRO) ? SColor(255, 130, 250, 190) : SColor(255, 255, 196, 70));
		Brillo(p, paso * 1.7f, escala(c, ta * 0.85f));
		Brillo(p, paso * 0.7f, escala(SColor(255, 255, 255, 255), ta));
	}
	irr::core::stringw stats;
	auto num = [](int32_t v) { return v < 0 ? irr::core::stringw(L"?") : irr::core::stringw(v); };
	if(link)
		stats = irr::core::stringw(L"LINK-") + irr::core::stringw(datos->level & 0xff) + L"   ATK " + num(datos->attack);
	else if(datos->type & TYPE_MONSTER)
		stats = irr::core::stringw(L"ATK ") + num(datos->attack) + L"   DEF " + num(datos->defense);
	const irr::core::recti rStats(x0, y0 + (int)(alto * 0.76f), x1, y1 - 3);
	fStats->draw(stats, rStats + irr::core::vector2di(1, 1), SColor((irr::u32)(200 * ta), 0, 0, 0), true, true);
	fStats->draw(stats, rStats, SColor((irr::u32)(255 * ta), 196, 228, 255), true, true);
}

struct { float ms = 0; int frames = 0; float peor = 0; } medida;
void Terminar() {
	if(_wgetenv(L"FINO_LOG") && medida.frames) {
		if(FILE* f = _wfopen(_wgetenv(L"FINO_LOG"), L"a")) {
			fprintf(f, "%s fps=%.1f peor=%.0fms\n", E.grande ? "grande" : "chica", medida.frames * 1000.f / medida.ms, medida.peor);
			fclose(f);
		}
	}
	medida = {};
	E.activo = false;
	E.oculta = false;
	E.carta = nullptr;
}

// --------- herramienta de pruebas ---------
std::wstring Env(const wchar_t* n) {
	const wchar_t* v = _wgetenv(n);
	return v ? v : L"";
}
int capturas_hechas = 0;
std::vector<float> capturas_pend;

void Capturar(const wchar_t* etiqueta) {
	const auto dir = Env(L"FINO_CAPTURA");
	if(dir.empty())
		return;
	auto img = mainGame->driver->createScreenShot();
	if(!img)
		return;
	std::wstring ruta = dir + L"\\" + std::to_wstring(++capturas_hechas) + L"_" + etiqueta + L".png";
	mainGame->driver->writeImageToFile(img, irr::io::path(ruta.c_str()));
	img->drop();
}

} // namespace

// invocaciones "grandes" (Extra Deck, Ritual, sacrificio o nivel 7+): llevan la animacion cinematografica
// el sonido de explosion es para Extra Deck, Ritual o con 3000+ ATK
bool InvocacionExplota(uint32_t code) {
	const auto* d = gDataManager->GetCardData(code);
	if(!d || !(d->type & TYPE_MONSTER) || (d->type & TYPE_TOKEN))
		return false;
	return (d->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL)) || (int32_t)d->attack >= 3000;
}

bool InvocacionGrande(uint32_t code, bool normal) {
	const auto* datos = gDataManager->GetCardData(code);
	if(!datos || !(datos->type & TYPE_MONSTER) || (datos->type & TYPE_TOKEN))
		return false;
	const bool extra = datos->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL);
	return extra || (int)(datos->level & 0xff) >= (normal ? 5 : 7);
}

// cartas que ya llegaron al campo pero no se dibujan hasta que empiece su invocacion
std::unordered_map<const ClientCard*, irr::u32> espera_invocar;
void EsperarInvocacion(ClientCard* pcard) {
	if(gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp || !pcard)
		return;
	espera_invocar[pcard] = mainGame->device->getTimer()->getTime();
}

int StartSummon(ClientCard* pcard, uint32_t code, Summon tipo) {
	espera_invocar.erase(pcard);
	if(gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp || !pcard || !(pcard->position & POS_FACEUP))
		return 0;
	IniciarTexturas();
	const auto* datos = gDataManager->GetCardData(code);
	bool grande = false, es_extra = false;
	if(datos && (datos->type & TYPE_MONSTER) && !(datos->type & TYPE_TOKEN)) {
		const bool extra = datos->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL);
		const int nivel = (int)(datos->level & 0xff);
		grande = extra || nivel >= (tipo == Summon::NORMAL ? 5 : 7);
		es_extra = extra;
	}
	if(E.camara_guardada && mainGame->camera) {
		mainGame->camera->setPosition(E.cam_pos);
		mainGame->camera->setTarget(E.cam_obj);
		mainGame->camera->setUpVector(E.cam_arriba);
		mainGame->camera->updateAbsolutePosition();
		mainGame->camera->render();
	}
	auto particulas = std::move(E.particulas);
	E = Estado{};
	E.particulas = std::move(particulas);
	mainGame->showcard = 0;
	E.activo = true;
	E.grande = grande;
	E.extra = es_extra;
	E.tipo = tipo;
	E.explota = InvocacionExplota(code);
	E.carta = pcard;
	E.code = code;
	E.oculta = grande;
	E.impacto_mundo = pcard->curPos;
	E.mecanica = 0;
	E.tinte = SColor(255, 255, 208, 86);
	if(datos) {
		if(datos->type & TYPE_FUSION) {
			E.mecanica = 1;
			E.tinte = SColor(255, 214, 114, 255);
		} else if(datos->type & TYPE_SYNCHRO) {
			E.mecanica = 2;
			E.tinte = SColor(255, 110, 248, 178);
		} else if(datos->type & TYPE_XYZ) {
			E.mecanica = 3;
			E.tinte = SColor(255, 255, 206, 86);
		} else if(datos->type & TYPE_LINK) {
			E.mecanica = 4;
			E.tinte = SColor(255, 68, 194, 255);
		} else if(datos->type & TYPE_RITUAL) {
			E.mecanica = 5;
			E.tinte = SColor(255, 96, 168, 255);
		}
	}
	const float dur = grande ? GRANDE_FIN : CHICA_FIN;
	if(_wgetenv(L"FINO_LOG")) {
		if(FILE* f = _wfopen(_wgetenv(L"FINO_LOG"), L"a")) {
			const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
			fprintf(f, "inicio %s %lld\n", grande ? "grande" : "chica", (long long)ms);
			fclose(f);
		}
	}
	if(!Env(L"FINO_CAPTURA").empty()) {
		if(grande)
			capturas_pend = { 150.f, 600.f, 1050.f, 1300.f, 1450.f, GRANDE_IMPACTO + 60.f, GRANDE_IMPACTO + 200.f, GRANDE_IMPACTO + 450.f };
		else if(capturas_hechas < 12)
			capturas_pend = { 60.f, 200.f, 400.f };
	}
	return (int)std::ceil((grande ? dur : 320.f) * 60.f / 1000.f);
}

bool Active() {
	return E.activo;
}

bool OcultaFino(const ClientCard* pcard);
bool HidesCard(const ClientCard* pcard) {
	if(OcultaFino(pcard))
		return true;
	if(!espera_invocar.empty()) {
		auto it = espera_invocar.find(pcard);
		if(it != espera_invocar.end()) {
			// por si la invocacion nunca llega (negada, etc.): a los 2,5 s se vuelve a ver
			if(mainGame->device->getTimer()->getTime() - it->second < 2500)
				return true;
			espera_invocar.erase(it);
		}
	}
	return E.activo && E.oculta && pcard == E.carta;
}

void DibujarCantoTablero();
namespace {
bool CalcularCamaraAtaque(const irr::core::vector3df& basePos, const irr::core::vector3df& baseObj,
						  irr::core::vector3df& offPos, irr::core::vector3df& offObj, irr::core::vector3df& offUp);
void DibujarAnillo3DTablero(const irr::core::vector3df& centro, float rInt, float rExt, float rotAng, SColor col, bool sumar);

bool CalcularCamaraInvocacion(const irr::core::vector3df& basePos, const irr::core::vector3df& baseObj,
							  irr::core::vector3df& offPos, irr::core::vector3df& offObj) {
	if(!E.activo || !E.grande || E.t < GRANDE_CAIDA || E.t >= GRANDE_FIN)
		return false;
	if(gGameConfig && gGameConfig->topdown_view)
		return false;
	float env = 0.f;
	if(E.t < GRANDE_IMPACTO) {
		const float u = clamp01((E.t - GRANDE_CAIDA) / (GRANDE_IMPACTO - GRANDE_CAIDA));
		env = easeInCubic(u);
	} else {
		const float u = clamp01((E.t - GRANDE_IMPACTO) / std::max(1.f, GRANDE_FIN - GRANDE_IMPACTO));
		env = (1.f - u) * (1.f - u);
	}
	if(env <= 0.002f)
		return false;
	const float zoomMag = E.extra ? 0.12f : 0.09f;
	const irr::core::vector3df toTarget = baseObj - basePos;
	offPos = toTarget * (zoomMag * env);
	offPos.Z -= 0.65f * env;
	offPos.X += (E.impacto_mundo.X - baseObj.X) * 0.22f * env;
	offObj = (E.impacto_mundo - baseObj) * (0.28f * env);
	return true;
}

// Portal 3D de invocacion sobre la casilla de destino + anillos 3D expansivos al aterrizar
void DibujarPortalInvocacion3D() {
	if(!E.activo && !(E.impacto_hecho && E.impacto_tam > 0.f))
		return;
	if(E.carta)
		E.impacto_mundo = E.carta->curPos;
	const irr::core::vector3df base(E.impacto_mundo.X, E.impacto_mundo.Y, 0.04f);
	const float seg = TiempoSegundos();

	// 1) Portal 3D de anticipacion mientras la carta Boss se presenta y cae hacia su zona
	if(E.activo && E.grande && !E.impacto_hecho) {
		const float ent = clamp01(E.t / 320.f);
		const float plunge = clamp01((E.t - GRANDE_CAIDA) / std::max(1.f, GRANDE_IMPACTO - GRANDE_CAIDA));
		const float rad = (0.78f + 0.10f * std::sin(seg * 5.2f)) * (1.f - 0.35f * plunge) * easeOutCubic(ent);
		const float a = ent * (0.75f + 0.25f * plunge);
		DibujarAnillo3DTablero(base, rad * 0.84f, rad, seg * (2.6f + 4.5f * plunge), escala(E.tinte, 0.85f * a), true);
		DibujarAnillo3DTablero(base, rad * 0.48f, rad * 0.58f, -seg * (4.0f + 6.0f * plunge), escala(SColor(255, 255, 250, 236), 0.72f * a), true);
		// Columna vertical translúcida de luz sobre la casilla destino
		const vector2df pBot = Pantalla(base);
		const vector2df pTop = Pantalla(base + irr::core::vector3df(0.f, 0.f, 3.4f));
		const float colW = (float)mainGame->driver->getScreenSize().Height * (0.045f + 0.025f * plunge);
		const vector2df q[4] = {
			{ pTop.X - colW * 0.55f, pTop.Y }, { pTop.X + colW * 0.55f, pTop.Y },
			{ pBot.X - colW, pBot.Y },         { pBot.X + colW, pBot.Y }
		};
		const SColor cTop(0, E.tinte.getRed(), E.tinte.getGreen(), E.tinte.getBlue());
		const SColor cBot = escala(E.tinte, 0.48f * a);
		const SColor cols[4] = { cTop, cTop, cBot, cBot };
		Quad4(tBlanco, q, cols, true);
	}

	// 2) Anillos expansivos 3D sobre el plano del tablero al aterrizar
	if(E.impacto_hecho && E.impacto_tam > 0.f) {
		const float u = E.t - E.t_impacto;
		if(u >= 0.f && u < 720.f) {
			const float k = clamp01(u / 680.f);
			const float rMax = E.grande ? (E.extra ? 3.25f : 2.65f) : 1.55f;
			const float rExt = 0.42f + rMax * easeOutCubic(k);
			const float rInt = std::max(0.05f, rExt - (E.grande ? 0.28f : 0.16f) * (1.f - 0.55f * k));
			DibujarAnillo3DTablero(base, rInt, rExt, seg * 1.5f, escala(E.tinte, (1.f - k) * 0.92f), true);
			if(E.grande && u > 55.f) {
				const float k2 = clamp01((u - 55.f) / 600.f);
				const float r2 = 0.28f + (rMax * 0.72f) * easeOutCubic(k2);
				const float r2i = std::max(0.04f, r2 - 0.16f * (1.f - 0.5f * k2));
				DibujarAnillo3DTablero(base, r2i, r2, -seg * 2.2f, escala(SColor(255, 255, 252, 240), (1.f - k2) * 0.75f), true);
			}
		}
	}
}
}

void Before3D() {
	auto cam = mainGame->camera;
	if(cam) {
		const bool sacude = (E.sacudida_dur > 0 && E.sacudida < E.sacudida_dur);
		irr::core::vector3df basePos = E.camara_guardada ? E.cam_pos : cam->getPosition();
		irr::core::vector3df baseObj = E.camara_guardada ? E.cam_obj : cam->getTarget();
		irr::core::vector3df baseUp = E.camara_guardada ? E.cam_arriba : cam->getUpVector();

		irr::core::vector3df atkPos(0.f, 0.f, 0.f), atkObj(0.f, 0.f, 0.f), atkUp(0.f, 0.f, 0.f);
		const bool camAtk = CalcularCamaraAtaque(basePos, baseObj, atkPos, atkObj, atkUp);
		irr::core::vector3df invPos(0.f, 0.f, 0.f), invObj(0.f, 0.f, 0.f);
		const bool camInv = !camAtk && CalcularCamaraInvocacion(basePos, baseObj, invPos, invObj);

		if(sacude || camAtk || camInv) {
			if(!E.camara_guardada) {
				E.cam_pos = basePos;
				E.cam_obj = baseObj;
				E.cam_arriba = baseUp;
				E.camara_guardada = true;
			}
			irr::core::vector3df shPos(0.f, 0.f, 0.f), shObj(0.f, 0.f, 0.f), shUp(0.f, 0.f, 0.f);
			if(sacude) {
				E.sacudida += (float)mainGame->delta_time;
				const float s = E.sacudida / 1000.f;
				const float k = E.sacudida_fuerza * std::exp(-s / 0.16f);
				const float pi2 = irr::core::PI * 2;
				shPos = irr::core::vector3df(std::sin(pi2 * 7.f * s) * k * 0.45f,
											 std::sin(pi2 * 5.3f * s + 1.f) * k * 0.35f,
											 -std::fabs(std::cos(pi2 * 8.5f * s)) * k);
				shObj = shPos * 0.4f + irr::core::vector3df(std::sin(pi2 * 6.f * s + 0.5f) * k * 0.25f, 0.f, std::sin(pi2 * 9.f * s) * k * 0.3f);
				shUp = irr::core::vector3df(std::sin(pi2 * 6.5f * s) * k * 0.12f, 0.f, 0.f);
			}
			cam->setPosition(E.cam_pos + atkPos + invPos + shPos);
			cam->setTarget(E.cam_obj + atkObj + invObj + shObj);
			cam->setUpVector(E.cam_arriba + atkUp + shUp);
			cam->updateAbsolutePosition();
			cam->render();
		} else if(E.camara_guardada) {
			cam->setPosition(E.cam_pos);
			cam->setTarget(E.cam_obj);
			cam->setUpVector(E.cam_arriba);
			cam->updateAbsolutePosition();
			cam->render();
			E.camara_guardada = false;
			E.sacudida_dur = 0;
		}
	}
	DibujarCantoTablero();
}

// Dibuja el grosor del tablero (cantos metalicos) para que se vea como una plancha 3D.
void DibujarCantoTablero() {
	if(!mainGame->dInfo.isInDuel)
		return;
	IniciarTexturas();
	auto driver = mainGame->driver;
	const float x0 = -1.f, x1 = 9.f, y0 = -4.f, y1 = 4.f, z0 = 0.f, z1 = -1.8f; // plancha gruesa: caja cerrada
	irr::video::SMaterial mat;
	mat.Lighting = false;
	mat.BackfaceCulling = false;
	mat.ZBuffer = irr::video::ECFN_DISABLED;
	mat.MaterialType = irr::video::EMT_SOLID;
	mat.TextureLayer[0].Texture = tLado;
	mat.TextureLayer[0].TextureWrapU = irr::video::ETC_REPEAT;
	driver->setTransform(irr::video::ETS_WORLD, irr::core::IdentityMatrix);
	driver->setMaterial(mat);
	auto cara = [&](float ax, float ay, float bx, float by, float rep, SColor col) {
		// arriba con la luz del borde, abajo se oscurece (se ve solida, no hueca)
		const SColor abajo(255, col.getRed() / 4, col.getGreen() / 4, col.getBlue() / 4);
		irr::video::S3DVertex v[4] = {
			irr::video::S3DVertex(ax, ay, z0, 0, 0, 1, col, 0, 0), irr::video::S3DVertex(bx, by, z0, 0, 0, 1, col, rep, 0),
			irr::video::S3DVertex(ax, ay, z1, 0, 0, 1, abajo, 0, 1), irr::video::S3DVertex(bx, by, z1, 0, 0, 1, abajo, rep, 1) };
		const irr::u16 ind[6] = { 0, 1, 2, 3, 2, 1 };
		driver->drawIndexedTriangleList(v, 4, ind, 2);
	};
	cara(x0, y0, x1, y0, 6, SColor(255, 90, 100, 115)); // fondo (lado del rival)
	// tapa de abajo: cierra la caja
	{
		const SColor c(255, 18, 20, 26);
		irr::video::S3DVertex v[4] = {
			irr::video::S3DVertex(x0, y0, z1, 0, 0, 1, c, 0, 0), irr::video::S3DVertex(x1, y0, z1, 0, 0, 1, c, 1, 0),
			irr::video::S3DVertex(x0, y1, z1, 0, 0, 1, c, 0, 1), irr::video::S3DVertex(x1, y1, z1, 0, 0, 1, c, 1, 1) };
		const irr::u16 ind[6] = { 0, 1, 2, 3, 2, 1 };
		driver->drawIndexedTriangleList(v, 4, ind, 2);
	}
	cara(x0, y0, x0, y1, 5, SColor(255, 128, 130, 138)); // izquierda
	cara(x1, y0, x1, y1, 5, SColor(255, 128, 130, 138)); // derecha
	cara(x0, y1, x1, y1, 6, SColor(255, 196, 198, 204)); // frente (lado del jugador)
	// filo de luz en la arista delantera
	{
		const SColor c(255, 235, 238, 245);
		irr::video::S3DVertex v[4] = {
			irr::video::S3DVertex(x0, y1, z0, 0, 0, 1, c, 0, 0), irr::video::S3DVertex(x1, y1, z0, 0, 0, 1, c, 1, 0),
			irr::video::S3DVertex(x0, y1, z0 - 0.05f, 0, 0, 1, SColor(255, 120, 125, 135), 0, 1), irr::video::S3DVertex(x1, y1, z0 - 0.05f, 0, 0, 1, SColor(255, 120, 125, 135), 1, 1) };
		const irr::u16 ind[6] = { 0, 1, 2, 3, 2, 1 };
		driver->drawIndexedTriangleList(v, 4, ind, 2);
	}
}

// fino_efectos.inc
void RayoDivino(const vector2df campo[4], float t);
void DibujarAreas();
void DibujarDestellos();
void DibujarInspeccion();
bool InspeccionActiva();
void DibujarSelectores();
void DibujarInfo3D();
void DibujarPosicion3D();
void CartaPanel3D(int id, irr::video::ITexture* tex, float x0, float y0, float w, float h, uint32_t code, float alfa, bool vaiven, float lift, bool sombra);
void DibujarPeligros();

void Draw2D() {
	if(!E.activo && E.particulas.empty())
		return;
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	auto driver = mainGame->driver;
	const auto pantalla = driver->getScreenSize();
	const float W = (float)pantalla.Width, H = (float)pantalla.Height;
	E.t += dt;
	if(E.activo) {
		medida.ms += (float)mainGame->delta_time;
		medida.frames++;
		medida.peor = std::max(medida.peor, (float)mainGame->delta_time);
		const float t = E.t;
		auto cardtxt = mainGame->imageManager.GetTextureCard(E.code, imgType::ART);
		if(E.grande) {
			if(codigoHD != E.code) {
				codigoHD = E.code;
				tCartaHD = nullptr;
				for(const wchar_t* ext : { L".png", L".jpg" }) {
					const std::wstring ruta = L"./pics/" + std::to_wstring(E.code) + ext;
					if(_waccess(ruta.c_str(), 0) == 0) {
						tCartaHD = mainGame->driver->getTexture(irr::io::path(ruta.c_str()));
						break;
					}
				}
			}
			if(tCartaHD && tCartaHD->getOriginalSize().Height > cardtxt->getOriginalSize().Height)
				cardtxt = tCartaHD;
		}
		vector2df campo[4];
		const bool hay_campo = E.carta && EsquinasCampo(E.carta, campo);
		if(E.grande) {
			const float alto = H * 0.50f, ancho = alto * CARD_IMG_WIDTH / (float)CARD_IMG_HEIGHT;
			const vector2df centro{ W * 0.5f, H * 0.39f };
			const float tSec = TiempoSegundos();
			const float burstFlash = (t < 380.f) ? std::pow(1.f - t / 380.f, 1.5f) : 0.f;
			float oscuro = 0.f;
			if(t < GRANDE_ENTRA) oscuro = easeOutCubic(clamp01(t / GRANDE_ENTRA));
			else if(t < GRANDE_CAIDA) oscuro = 1.f;
			else oscuro = 1.f - clamp01((t - GRANDE_CAIDA) / (GRANDE_IMPACTO - GRANDE_CAIDA));

			// 1) Fondo GPU por mecanica (Fusion / Sincro / Xyz / Link / Ritual / Boss Oro) con fallback clasico
			bool fondoGPU = false;
			if(oscuro > 0.005f && (!gGameConfig || gGameConfig->ultra_duel_vfx)) {
				fondoGPU = shaders::DrawSummonBackdrop(
					driver, E.mecanica, tSec,
					centro.X / std::max(1.f, W), centro.Y / std::max(1.f, H),
					oscuro, burstFlash, oscuro * 0.82f, E.tinte);
			}
			if(!fondoGPU && oscuro > 0.f) {
				driver->draw2DRectangle(SColor((irr::u32)(172 * oscuro), 4, 6, 14), irr::core::recti(0, 0, (int)W, (int)H));
				if(t < GRANDE_CAIDA) {
					const float rayos = clamp01(t / 400.f);
					const float diag = std::sqrt(W * W + H * H);
					for(int i = 0; i < 7; ++i) {
						const float ang = i * irr::core::PI / 7 + t / 1000.f * 0.3f;
						const float ancho_r = alto * ((i % 2) ? 0.10f : 0.16f);
						QuadRotado(tRayo, centro, ancho_r, diag * 2.2f, ang, escala(E.tinte, 0.30f * rayos), true);
					}
					Brillo(centro, alto * 1.6f, escala(E.tinte, 0.55f * rayos));
				}
			}

			// Foil asignado por mecanica para que cada Boss brille en 3D real
			static constexpr int kFoilPorMecanica[6] = { 5, 0, 2, 4, 1, 3 };
			const int foilIdx = kFoilPorMecanica[std::max(0, std::min(5, E.mecanica))];

			if(t < GRANDE_CAIDA) {
				const float e = clamp01(t / GRANDE_ENTRA);
				const float sc = 0.52f + 0.48f * easeOutBack(e);
				const float flota = std::sin(t / 1000.f * 2.7f) * H * 0.009f;
				const vector2df c{ centro.X, centro.Y + flota };
				const float cardAlpha = clamp01(e * 1.75f);

				EmitirMotas(c, ancho, alto, dt);

				// Carta Boss en 3D real con shader GPU + foil holografico + giro heroico de entrada
				Holo H3D{};
				const float spinIn = 1.f - easeOutCubic(e);
				H3D.ty = -0.74f * spinIn + std::sin(t / 1000.f * 2.1f) * 0.14f;
				H3D.tx = 0.26f * spinIn + std::sin(t / 1000.f * 2.6f) * 0.065f;
				H3D.lx = 0.5f + 0.42f * std::sin(t / 1000.f * 2.4f - 0.8f);
				H3D.ly = 0.38f + 0.22f * std::cos(t / 1000.f * 1.9f);
				H3D.lift = 1.f;
				giro_carta = -0.14f * spinIn + std::sin(t / 1000.f * 1.7f) * 0.014f;
				DibujarCarta3D(cardtxt, H3D, c.X, c.Y, ancho * sc, alto * sc, true, cardAlpha, true, foilIdx);
				giro_carta = 0.f;

				if(burstFlash > 0.01f)
					Brillo(c, alto * 2.1f, escala(SColor(255, 255, 252, 240), burstFlash * 0.72f));
			} else if(t < GRANDE_IMPACTO && hay_campo) {
				// Anticipacion 3D: se levanta e inclina atras antes de caer acelerando sobre su casilla
				const float tAnt = 175.f;
				const float u = t - GRANDE_CAIDA;
				if(u < tAnt) {
					const float k = easeInOutSine(u / tAnt);
					const float sc = 1.f - 0.11f * k;
					Holo H3D{};
					H3D.tx = 0.30f * k;
					H3D.ty = 0.12f * k;
					H3D.lx = 0.5f + 0.25f * k;
					H3D.ly = 0.30f;
					H3D.lift = 1.f;
					giro_carta = 0.05f * k;
					DibujarCarta3D(cardtxt, H3D, centro.X, centro.Y - H * 0.038f * k, ancho * sc, alto * sc, true, 1.f, true, foilIdx);
					giro_carta = 0.f;
				} else {
					vector2df desde[4], esq[4];
					EsquinasRect({ centro.X, centro.Y - H * 0.038f }, ancho * 0.89f, alto * 0.89f, 0.05f, 0.f, desde);
					const float k = easeInCubic(clamp01((u - tAnt) / (GRANDE_IMPACTO - GRANDE_CAIDA - tAnt)));
					for(int i = 0; i < 4; ++i)
						esq[i] = desde[i] + (campo[i] - desde[i]) * k;
					const vector2df c = Centro(esq);
					Brillo(c, (esq[3] - esq[0]).getLength() * 1.45f, escala(E.tinte, 0.62f * k));
					Quad(cardtxt, esq, SColor(255, 255, 255, 255), false);
				}
			}
			if(t < GRANDE_CAIDA + 120.f) {
				const float ap = clamp01((t - 200.f) / 360.f) * (1.f - clamp01((t - GRANDE_CAIDA) / 120.f));
				DibujarFranja({ W * 0.5f, centro.Y + alto * 0.5f + H * 0.105f }, W * 0.62f, H * 0.165f, ap);
			}
			if(t >= GRANDE_IMPACTO && !E.impacto_hecho) {
				if(hay_campo)
					Impacto(Centro(campo), std::fabs(campo[2].Y - campo[0].Y) + 1);
				else
					E.impacto_hecho = true, E.oculta = false;
			}
			if(t >= GRANDE_FIN)
				Terminar();
		} else {
			// invocacion rapida: la carta ya llego con su movimiento normal; aqui solo el golpe
			// esperar a que la carta termine de llegar a su zona: si no, el aro sale donde va volando
			const bool llegando = E.carta && (E.carta->is_moving || E.carta->aniFrame > 0) && t < 1500.f;
			if(t >= CHICA_IMPACTO && !E.impacto_hecho && !llegando) {
				if(hay_campo)
					Impacto(Centro(campo), std::fabs(campo[2].Y - campo[0].Y) + 1);
				else
					E.impacto_hecho = true, E.oculta = false;
			}
			if((E.impacto_hecho && t >= E.t_impacto + CHICA_FIN) || t >= 2500.f)
				Terminar();
		}
	}
	// impacto: destello radial + rayos estelares (los aros 3D en el tablero los dibuja DibujarPortalInvocacion3D)
	if(E.impacto_hecho && E.impacto_tam > 0) {
		const float u = E.t - E.t_impacto;
		const float A = E.impacto_tam;
		const vector2df c = E.impacto_centro;
		if(u < 420.f) {
			const float k = clamp01(u / 420.f);
			Brillo(c, A * (E.grande ? 3.2f : 2.0f) * (0.7f + 0.3f * k), escala(SColor(255, 255, 250, 232), 1.f - k));
			Brillo(c, A * 1.45f, escala(E.tinte, 1.f - k));
			if(E.grande)
				for(int i = 0; i < 12; ++i) {
					const float ang = i * irr::core::PI * 2 / 12 + 0.2f;
					const vector2df dir(std::sin(ang), -std::cos(ang) * 0.62f);
					const float largo = A * (0.85f + 1.75f * easeOutCubic(k)) * ((i % 2) ? 0.72f : 1.f);
					QuadRotado(tRayo, c + dir * largo * 0.5f, A * 0.16f, largo, std::atan2(dir.Y, dir.X) + irr::core::PI / 2 + irr::core::PI,
							   escala(E.tinte, (1.f - k) * 0.92f), true);
				}
		}
		if(u > 760.f && E.particulas.empty() && !E.activo)
			E.impacto_tam = 0;
	}
	DibujarParticulas(dt);
	// capturas para revisar la animacion
	if(!capturas_pend.empty() && E.t >= capturas_pend.front()) {
		capturas_pend.erase(capturas_pend.begin());
		Capturar((std::to_wstring((int)E.t) + L"ms").c_str());
	}
}

void DevTick() {
	static int paso = 0;
	static uint32_t espera = 0;
	// prueba: mostrar en el panel la ultima carta boca arriba del campo
	if(mainGame->dInfo.isInDuel && !Env(L"FINO_PANEL").empty()) {
		static float t_panel = 0;
		t_panel += (float)mainGame->delta_time;
		if(t_panel > 3000) {
			t_panel = 0;
			for(int p = 0; p < 2; ++p)
				for(auto pc : mainGame->dField.mzone[p])
					if(pc && pc->code && (pc->position & POS_FACEUP))
						mainGame->ShowCardInfo(pc->code);
		}
	}
	if(paso >= 2 || !mainGame->coreloaded)
		return;
	const auto rep = Env(L"FINO_REPETICION");
	if(rep.empty()) {
		paso = 2;
		return;
	}
	espera += mainGame->delta_time;
	if(paso == 0 && mainGame->wMainMenu->isVisible() && espera > 1500) {
		GUIUtils::ClickButton(mainGame->device, mainGame->btnReplayMode);
		paso = 1;
		espera = 0;
	} else if(paso == 1 && mainGame->wReplay->isVisible() && espera > 1500) {
		open_file = true;
		open_file_name = epro::path_string(rep.begin(), rep.end());
		GUIUtils::ClickButton(mainGame->device, mainGame->btnLoadReplay);
		paso = 2;
	}
}


// ============================================================================
// HUD Fino (estilo Master Duel): vidas, contadores, aura de cartas fuertes,
// panel lateral de la carta y arco de caida de las cartas que entran al campo
// ============================================================================
float reloj = 0; // ms
irr::video::ITexture* tEstrella = nullptr;
irr::video::ITexture* tDisco = nullptr;
irr::video::ITexture* tAro = nullptr;
irr::video::ITexture* tHex = nullptr;
irr::video::ITexture* tHexAro = nullptr;
irr::gui::CGUITTFont* fLP = nullptr;      // numero grande de vida
irr::gui::CGUITTFont* fNom = nullptr;     // nombres / cabecera
irr::gui::CGUITTFont* fPan = nullptr;     // datos del panel
irr::gui::CGUITTFont* fMini = nullptr;    // textos chicos

irr::video::ITexture* tAura = nullptr;

namespace {
float fuentesH = 0;
} // namespace

void TexturasHUD() {
	IniciarTexturas();
	if(tAura)
		return;
	auto driver = mainGame->driver;
	tAura = CrearTextura(driver, "fino_aura", 128, 160, [](float x, float y) {
		const float d = std::pow(std::pow(std::fabs(x), 8.f) + std::pow(std::fabs(y), 8.f), 1.f / 8.f);
		const float borde = 0.74f;
		if(d < borde)
			return std::exp(-std::pow((borde - d) / 0.035f, 2.f)) * 0.7f;
		return std::exp(-std::pow((d - borde) / 0.11f, 2.f));
	});
	tEstrella = CrearTextura(driver, "fino_estrella", 64, 64, [](float x, float y) {
		// estrella de 5 puntas rellena
		const float r = std::sqrt(x * x + y * y);
		const float a = std::atan2(x, -y);
		const float k = std::cos(std::fmod(a + irr::core::PI * 2 + irr::core::PI / 5, irr::core::PI * 2 / 5) - irr::core::PI / 5);
		const float radio = 0.42f / (k * 0.55f + 0.45f) * 0.95f;
		return 1 - suave(radio - 0.05f, radio + 0.03f, r);
	});
	tDisco = CrearTextura(driver, "fino_disco", 128, 128, [](float x, float y) {
		return 1 - suave(0.92f, 0.98f, std::sqrt(x * x + y * y));
	});
	tAro = CrearTextura(driver, "fino_aro", 128, 128, [](float x, float y) {
		const float r = std::sqrt(x * x + y * y);
		return suave(0.74f, 0.79f, r) * (1 - suave(0.92f, 0.98f, r));
	});
	auto hex = [](float x, float y) { return std::max(std::fabs(y) / 0.866f, (1.732f * std::fabs(x) + std::fabs(y)) / 1.732f); };
	tHex = CrearTextura(driver, "fino_hex", 128, 128, [](float x, float y) {
		const float d = std::max(std::fabs(y) / 0.866f, (1.732f * std::fabs(x) + std::fabs(y)) / 1.732f);
		return 1 - suave(0.92f, 0.97f, d);
	});
	tHexAro = CrearTextura(driver, "fino_hexaro", 128, 128, [](float x, float y) {
		const float d = std::max(std::fabs(y) / 0.866f, (1.732f * std::fabs(x) + std::fabs(y)) / 1.732f);
		return suave(0.80f, 0.85f, d) * (1 - suave(0.92f, 0.97f, d));
	});
	(void)hex;
}

irr::gui::CGUITTFont* Fuente(const wchar_t* preferida, float tam) {
	auto tf = gGameConfig->textfont;
	tf.size = (uint8_t)std::min(std::max(tam, 9.f), 90.f);
#ifdef _WIN32
	if(preferida && _waccess(preferida, 0) == 0)
		tf.font = preferida;
#else
	if(preferida && _waccess(preferida, 0) == 0)
		tf.font = fino_w2u8(preferida);
#endif
	auto f = irr::gui::CGUITTFont::createTTFont(mainGame->env, tf, gGameConfig->fallbackFonts);
	return f ? f : mainGame->textFont;
}

const wchar_t* BuscarFuenteSistema(EstiloFuente estilo) {
	auto elegir = [](std::initializer_list<const wchar_t*> candidatas) -> const wchar_t* {
		for(const wchar_t* ruta : candidatas) {
			if(ruta && _waccess(ruta, 0) == 0)
				return ruta;
		}
		return nullptr;
	};
	switch(estilo) {
	case EstiloFuente::BLACK_ITALIC:
#ifdef _WIN32
		return elegir({ L"C:/Windows/Fonts/seguibli.ttf", L"C:/Windows/Fonts/segoeuiz.ttf" });
#elif defined(__APPLE__)
		return elegir({
			L"/System/Library/Fonts/Supplemental/Arial Bold Italic.ttf",
			L"/System/Library/Fonts/Supplemental/Trebuchet MS Bold Italic.ttf",
			L"/System/Library/Fonts/SFNSItalic.ttf",
			L"/System/Library/Fonts/SFNS.ttf"
		});
#else
		return elegir({
			L"/usr/share/fonts/noto/NotoSans-BlackItalic.ttf",
			L"/usr/share/fonts/noto/NotoSans-BoldItalic.ttf",
			L"/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf",
			L"/usr/share/fonts/TTF/DejaVuSans-BoldOblique.ttf",
			L"/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf"
		});
#endif
	case EstiloFuente::BLACK:
#ifdef _WIN32
		return elegir({ L"C:/Windows/Fonts/seguibl.ttf", L"C:/Windows/Fonts/segoeuib.ttf" });
#elif defined(__APPLE__)
		return elegir({
			L"/System/Library/Fonts/Supplemental/Arial Black.ttf",
			L"/System/Library/Fonts/Supplemental/Arial Bold.ttf",
			L"/System/Library/Fonts/SFNS.ttf"
		});
#else
		return elegir({
			L"/usr/share/fonts/noto/NotoSans-Black.ttf",
			L"/usr/share/fonts/noto/NotoSans-Bold.ttf",
			L"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
			L"/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
			L"/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"
		});
#endif
	case EstiloFuente::BOLD:
#ifdef _WIN32
		return elegir({ L"C:/Windows/Fonts/segoeuib.ttf" });
#elif defined(__APPLE__)
		return elegir({
			L"/System/Library/Fonts/Supplemental/Arial Bold.ttf",
			L"/System/Library/Fonts/Supplemental/Trebuchet MS Bold.ttf",
			L"/System/Library/Fonts/SFNS.ttf"
		});
#else
		return elegir({
			L"/usr/share/fonts/noto/NotoSans-Bold.ttf",
			L"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
			L"/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
			L"/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"
		});
#endif
	case EstiloFuente::SEMIBOLD:
#ifdef _WIN32
		return elegir({ L"C:/Windows/Fonts/seguisb.ttf", L"C:/Windows/Fonts/segoeui.ttf" });
#elif defined(__APPLE__)
		return elegir({
			L"/System/Library/Fonts/SFNS.ttf",
			L"/System/Library/Fonts/Supplemental/Arial.ttf",
			L"/System/Library/Fonts/Helvetica.ttc"
		});
#else
		return elegir({
			L"/usr/share/fonts/noto/NotoSans-Medium.ttf",
			L"/usr/share/fonts/noto/NotoSans-Regular.ttf",
			L"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
			L"/usr/share/fonts/TTF/DejaVuSans.ttf",
			L"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
		});
#endif
	}
	return nullptr;
}

void FuentesHUD() {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	if(fLP && std::fabs(H - fuentesH) < 1)
		return;
	fuentesH = H;
	const wchar_t* negrita = BuscarFuenteSistema(EstiloFuente::BOLD);
	const wchar_t* negra = BuscarFuenteSistema(EstiloFuente::BLACK);
	fLP = Fuente(negra, H * 0.046f);
	fNom = Fuente(negrita, H * 0.022f);
	fPan = Fuente(negrita, H * 0.02f);
	fMini = Fuente(nullptr, H * 0.017f);
}

// rectangulo con degradado vertical u horizontal
void RectV(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, bool sumar) {
	const vector2df c[4] = { { x0, y0 }, { x1, y0 }, { x0, y1 }, { x1, y1 } };
	const SColor col[4] = { arriba, arriba, abajo, abajo };
	Quad4(tBlanco, c, col, sumar);
}
void RectH(float x0, float y0, float x1, float y1, SColor izq, SColor der) {
	const vector2df c[4] = { { x0, y0 }, { x1, y0 }, { x0, y1 }, { x1, y1 } };
	const SColor col[4] = { izq, der, izq, der };
	Quad4(tBlanco, c, col, false);
}
void Linea(float x0, float y0, float x1, float y1, float g, SColor c) {
	RectV(x0, y0, x1 + g, y1 + g, c, c);
}
void Contorno(float x0, float y0, float x1, float y1, float g, SColor c) {
	Linea(x0, y0, x1, y0, g, c);
	Linea(x0, y1, x1, y1, g, c);
	Linea(x0, y0, x0, y1, g, c);
	Linea(x1, y0, x1, y1, g, c);
}
void Icono(irr::video::ITexture* t, float cx, float cy, float tam, SColor c, bool sumar) {
	const vector2df q[4] = { { cx - tam / 2, cy - tam / 2 }, { cx + tam / 2, cy - tam / 2 }, { cx - tam / 2, cy + tam / 2 }, { cx + tam / 2, cy + tam / 2 } };
	alfa_textura = true;
	Quad(t, q, c, sumar);
	alfa_textura = false;
}

// texturas sueltas de ./textures/fino/<rel>.png (nullptr si no esta)
irr::video::ITexture* TexFino(const std::string& rel) {
	static std::unordered_map<std::string, irr::video::ITexture*> cache;
	auto it = cache.find(rel);
	if(it != cache.end())
		return it->second;
	irr::video::ITexture* t = nullptr;
	const std::string ruta = "./textures/fino/" + rel + ".png";
	if(std::ifstream(ruta).good())
		t = mainGame->driver->getTexture(ruta.c_str());
	cache[rel] = t;
	return t;
}
// medalla del panel de la carta, con sombra
void MedallaInfo(irr::video::ITexture* t, float cx, float cy, float tam, float a) {
	alfa_textura = true;
	Icono(tDisco, cx, cy + tam * 0.06f, tam * 1.02f, SColor((irr::u32)(140 * a), 0, 0, 0));
	alfa_textura = false;
	Icono(t, cx, cy, tam, SColor((irr::u32)(255 * a), 255, 255, 255));
}
const char* NombreAtributo(uint32_t tipo, uint32_t attr) {
	if(tipo & TYPE_SPELL) return "magica";
	if(tipo & TYPE_TRAP) return "trampa";
	if(attr & 0x01) return "tierra";
	if(attr & 0x02) return "agua";
	if(attr & 0x04) return "fuego";
	if(attr & 0x08) return "viento";
	if(attr & 0x10) return "luz";
	if(attr & 0x20) return "oscuridad";
	if(attr & 0x40) return "divino";
	return nullptr;
}

void Texto(irr::gui::CGUITTFont* f, const std::wstring& s, irr::core::recti r, SColor color, bool hcentro, const irr::core::recti* clip) {
	const irr::core::ustring txt(s.c_str());
	// Solo sombra suave para texto claro (evita ensuciar texto oscuro sobre chips dorados)
	if(color.getRed() + color.getGreen() + color.getBlue() > 300)
		f->drawustring(txt, r + irr::core::vector2di(1, 1), SColor(color.getAlpha() / 2, 0, 0, 0), hcentro, true, clip);
	f->drawustring(txt, r, color, hcentro, true, clip);
}
int AnchoTexto(irr::gui::CGUITTFont* f, const std::wstring& s) {
	return (int)f->getDimensionustring(irr::core::ustring(s.c_str())).Width;
}

// color del marco de la carta (como el borde fisico de la carta)
SColor ColorMarco(uint32_t type) {
	if(type & TYPE_LINK) return SColor(255, 30, 90, 175);
	if(type & TYPE_XYZ) return SColor(255, 45, 45, 55);
	if(type & TYPE_SYNCHRO) return SColor(255, 205, 205, 210);
	if(type & TYPE_FUSION) return SColor(255, 130, 60, 160);
	if(type & TYPE_RITUAL) return SColor(255, 70, 120, 200);
	if(type & TYPE_SPELL) return SColor(255, 20, 150, 130);
	if(type & TYPE_TRAP) return SColor(255, 180, 40, 120);
	if(type & TYPE_TOKEN) return SColor(255, 140, 140, 140);
	if(type & TYPE_EFFECT) return SColor(255, 200, 100, 40);
	return SColor(255, 205, 165, 70);
}
SColor ColorCarta(uint32_t type) {
	if(type & TYPE_LINK) return SColor(255, 70, 150, 255);
	if(type & TYPE_XYZ) return SColor(255, 170, 180, 210);
	if(type & TYPE_SYNCHRO) return SColor(255, 235, 240, 255);
	if(type & TYPE_FUSION) return SColor(255, 190, 110, 255);
	if(type & TYPE_RITUAL) return SColor(255, 90, 160, 255);
	return SColor(255, 255, 190, 70);
}
// brillo del color de la carta
SColor ColorAura(uint32_t type) {
	if(type & TYPE_LINK) return SColor(255, 60, 140, 255);
	if(type & TYPE_XYZ) return SColor(255, 190, 160, 255);
	if(type & TYPE_SYNCHRO) return SColor(255, 235, 242, 255);
	if(type & TYPE_FUSION) return SColor(255, 200, 90, 255);
	if(type & TYPE_RITUAL) return SColor(255, 80, 170, 255);
	if(type & TYPE_PENDULUM) return SColor(255, 60, 230, 170);
	if(type & TYPE_EFFECT) return SColor(255, 255, 135, 35);
	return SColor(255, 255, 215, 90);
}
SColor ColorAtributo(uint32_t at) {
	if(at & ATTRIBUTE_LIGHT) return SColor(255, 230, 190, 40);
	if(at & ATTRIBUTE_DARK) return SColor(255, 120, 50, 150);
	if(at & ATTRIBUTE_WATER) return SColor(255, 40, 120, 210);
	if(at & ATTRIBUTE_FIRE) return SColor(255, 210, 50, 30);
	if(at & ATTRIBUTE_EARTH) return SColor(255, 140, 95, 50);
	if(at & ATTRIBUTE_WIND) return SColor(255, 50, 160, 70);
	return SColor(255, 200, 170, 60);
}

namespace {
const char* const NOMBRES_TIPO[25] = { "guerrero", "lanzador", "hada", "demonio", "zombi", "maquina", "aqua", "piro", "roca", "bestia_alada", "planta", "insecto",
	"trueno", "dragon", "bestia", "guerrero_bestia", "dinosaurio", "pez", "serpiente_marina", "reptil", "psiquico", "bestia_divina", "creador_divino", "wyrm", "ciberso" };

struct VidaVis {
	float mostrado = -1.f;
	float estela = -1.f;
	float estela_espera = 0.f;
	int max_lp = 8000;
	bool max_init = false;
	int ultimo = -1;
	float golpe = 0.f;
	float cura = 0.f;
	float flota = -1.f;
	std::wstring flota_txt;
	bool flota_dano = true;
	float hover = 0.f;
	irr::core::recti rect = { 0, 0, 0, 0 };
};
int lpframe_antes = 0;
VidaVis vida[2];

SColor MezclarColorLP(SColor a, SColor b, float t) {
	t = clamp01(t);
	auto lerpU = [t](irr::u32 x, irr::u32 y) -> irr::u32 {
		return (irr::u32)std::lround((float)x + ((float)y - (float)x) * t);
	};
	return SColor(lerpU(a.getAlpha(), b.getAlpha()), lerpU(a.getRed(), b.getRed()),
				  lerpU(a.getGreen(), b.getGreen()), lerpU(a.getBlue(), b.getBlue()));
}

std::wstring FormatearLP(int v) {
	if(v < 0) v = 0;
	std::wstring s = std::to_wstring(v);
	std::wstring out;
	const size_t n = s.size();
	for(size_t i = 0; i < n; ++i) {
		if(i > 0 && (n - i) % 3 == 0)
			out.push_back(L',');
		out.push_back(s[i]);
	}
	return out;
}

std::unordered_map<const ClientCard*, float> arcos; // carta -> duracion total del arco (ms)
std::unordered_map<const ClientCard*, float> alturas; // carta -> altura del salto de un viaje

// emblema del jugador: medallon redondo con aro dorado (tu) o carmesi (rival), halo de turno y avatar/inicial
void Emblema(float cx, float cy, float tam, bool rival, const std::wstring& nombre, SColor col, float auraTurno, float hoverBoost, float critPulse) {
	const SColor aroBase = rival ? SColor(255, 224, 78, 66) : SColor(255, 236, 192, 74);
	const SColor aro = MezclarColorLP(aroBase, SColor(255, 255, 240, 196), hoverBoost * 0.35f + auraTurno * 0.22f);
	if(auraTurno > 0.02f || hoverBoost > 0.02f) {
		const SColor haloCol = rival ? SColor(255, 235, 68, 56) : SColor(255, 255, 198, 64);
		Brillo({ cx, cy }, tam * (1.65f + 0.15f * auraTurno), escala(haloCol, 0.24f * auraTurno + 0.16f * hoverBoost));
	}
	if(critPulse > 0.02f)
		Brillo({ cx, cy }, tam * 1.85f, escala(SColor(255, 255, 52, 46), 0.32f * critPulse));
	Icono(tDisco, cx, cy, tam * 1.03f, SColor(245, 12, 14, 22));
	const bool cara = DibujarCara(rival ? 1 : 0, cx, cy, tam * 0.84f);
	if(!cara)
		Icono(tDisco, cx, cy, tam * 0.78f, Oscuro(col, 0.44f));
	Icono(tAro, cx, cy, tam, aro);
	for(int k = 0; k < 4; ++k) {
		const float a = irr::core::PI / 4 + k * irr::core::PI / 2;
		Icono(tDisco, cx + std::cos(a) * tam * 0.47f, cy + std::sin(a) * tam * 0.47f, tam * 0.15f, aro);
	}
	if(cara)
		return;
	const std::wstring ini = nombre.empty() ? L"?" : std::wstring(1, (wchar_t)towupper(nombre[0]));
	const int w = AnchoTexto(fNom, ini);
	Texto(fNom, ini, irr::core::recti((int)(cx - w / 2.f), (int)(cy - tam / 2), (int)(cx + w / 2.f + 2), (int)(cy + tam / 2)), SColor(255, 255, 255, 255));
}
}

void FinDuelo();
bool lp_en_duelo = false; // se apaga al salir del duelo (FinDuelo)
// ---- espera del rival: cristales de mana que se llenan debajo del turno
bool esperando = false;
float esperando_t = 0;
irr::video::ITexture* tCristal = nullptr;
void Esperando(bool si) {
	if(si && !esperando)
		esperando_t = 0;
	esperando = si;
}

// arco de anillo de a0 a a1 (radianes, 0 = arriba, sentido del reloj)
void Arco(float cx, float cy, float r0, float r1, float a0, float a1, SColor c, bool sumar) {
	const int n = std::max(2, (int)(std::fabs(a1 - a0) / 0.06f));
	for(int i = 0; i < n; ++i) {
		const float u0 = a0 + (a1 - a0) * i / n, u1 = a0 + (a1 - a0) * (i + 1) / n;
		const vector2df q[4] = { { cx + std::sin(u0) * r1, cy - std::cos(u0) * r1 }, { cx + std::sin(u1) * r1, cy - std::cos(u1) * r1 },
								 { cx + std::sin(u0) * r0, cy - std::cos(u0) * r0 }, { cx + std::sin(u1) * r0, cy - std::cos(u1) * r0 } };
		Quad(tBlanco, q, c, sumar);
	}
}

// reloj del turno: barra circular alrededor del hexagono que se va vaciando
void RelojTurno(float cx, float cy, float tam) {
	const auto& d = mainGame->dInfo;
	// en la repeticion de prueba (FINO_DEMO) se ve con un tiempo inventado para revisarlo
	static const bool demo = _wgetenv(L"FINO_DEMO") != nullptr;
	if(!demo && (d.isReplay || d.isSingleMode || d.player_type >= 7 || !d.time_limit || d.time_player > 1))
		return;
	const int p = demo ? (int)(reloj / 30000.f) % 2 : d.time_player;
	const float frac = demo ? 1 - std::fmod(reloj / 30000.f, 1.f) : clamp01((float)d.time_left[p] / d.time_limit);
	const float r1 = tam * 0.7f, r0 = tam * 0.61f;
	const float dos_pi = 2 * irr::core::PI;
	const bool mio = p == 0;
	SColor col = mio ? SColor(255, 255, 200, 60) : SColor(255, 235, 70, 55);
	if(frac < 0.25f) {
		const float k = 0.5f + 0.5f * std::sin(TiempoSegundos() * irr::core::PI * 4.f);
		col = SColor(255, 255, (irr::u32)(70 + 60 * k), 40);
	}
	// riel oscuro con filo dorado
	Arco(cx, cy, r0 - tam * 0.02f, r1 + tam * 0.02f, 0, dos_pi, SColor(235, 18, 16, 22), false);
	Arco(cx, cy, r1 + tam * 0.015f, r1 + tam * 0.03f, 0, dos_pi, SColor(200, 150, 125, 70), false);
	// lo que queda: desde arriba en el sentido del reloj
	if(frac > 0) {
		Arco(cx, cy, r0, r1, 0, dos_pi * frac, col, false);
		Arco(cx, cy, r0, r0 + (r1 - r0) * 0.35f, 0, dos_pi * frac, escala(SColor(255, 255, 255, 255), 0.25f), true);
		// punta brillante
		const float a = dos_pi * frac, rm = (r0 + r1) / 2;
		Brillo({ cx + std::sin(a) * rm, cy - std::cos(a) * rm }, tam * 0.32f, escala(col, 0.9f));
	}
}

void DibujarEspera(float cx, float y, float tam) {
	static const bool demo = _wgetenv(L"FINO_DEMO") != nullptr;
	if(!esperando && !demo)
		return;
	esperando_t += (float)std::min<uint32_t>(mainGame->delta_time, 50);
	if(!tCristal) {
		// rombo de gema con caras (la luz entra por la izquierda)
		tCristal = CrearTextura(mainGame->driver, "fino_cristal2", 96, 96, [](float x, float y) {
			const float r = std::fabs(x) + std::fabs(y);
			if(r > 0.96f)
				return 0.f;
			const float borde = clamp01((0.96f - r) / 0.06f);
			const float cara = x < 0 ? 1.f : 0.72f;
			const float filo = r > 0.84f ? 1.15f : 1.f;
			return clamp01(borde * cara * filo);
		});
	}
	const float a = clamp01(esperando_t / 250.f);
	const int N = 3;
	const float ch = tam * 0.44f, cw = ch * 0.78f, paso = cw * 1.45f;
	const float ciclo = 2400.f, t = std::fmod(esperando_t, ciclo);
	for(int i = 0; i < N; ++i) {
		const float x = cx + (i - (N - 1) / 2.f) * paso, cy0 = y + ch * 0.5f + std::sin(esperando_t / 420.f + i * 1.3f) * tam * 0.03f;
		// cada cristal se llena uno detras de otro y al final se vacian todos juntos
		float f = clamp01((t - i * 500.f) / 600.f);
		if(t > ciclo - 350.f)
			f *= clamp01((ciclo - t) / 350.f);
		const vector2df q[4] = { { x - cw / 2, cy0 - ch / 2 }, { x + cw / 2, cy0 - ch / 2 }, { x - cw / 2, cy0 + ch / 2 }, { x + cw / 2, cy0 + ch / 2 } };
		Brillo({ x, cy0 }, ch * 1.6f, escala(SColor(255, 60, 150, 255), a * (0.15f + 0.35f * f)));
		const SColor vacio((irr::u32)(230 * a), 30, 38, 60);
		const SColor cs[4] = { vacio, vacio, vacio, vacio };
		alfa_textura = true; // solo el rombo, sin el cuadro de fondo
		Quad4(tCristal, q, cs, false, irr::core::rectf(0, 0, 1, 1));
		alfa_textura = false;
		if(f > 0) {
			// liquido de mana: solo la parte de abajo del rombo
			const float yt = cy0 + ch / 2 - ch * f;
			const vector2df ql[4] = { { x - cw / 2, yt }, { x + cw / 2, yt }, { x - cw / 2, cy0 + ch / 2 }, { x + cw / 2, cy0 + ch / 2 } };
			const SColor arriba = escala(SColor(255, 140, 230, 255), a), abajo = escala(SColor(255, 40, 110, 255), a);
			const SColor cl[4] = { arriba, arriba, abajo, abajo };
			Quad4(tCristal, ql, cl, true, irr::core::rectf(0, 1 - f, 1, 1));
			if(f < 1)
				Brillo({ x, yt }, cw * 0.9f, escala(SColor(255, 220, 250, 255), a * 0.8f));
		}
	}
	if(fMini) {
		const std::wstring txt = Tr(L"WAITING", L"ESPERANDO");
		const int w = AnchoTexto(fMini, txt);
		const float puntos = std::fmod(esperando_t / 400.f, 4.f);
		std::wstring con = txt + std::wstring((size_t)puntos, L'.');
		const float ty = y + ch + tam * 0.12f;
		Texto(fMini, con, irr::core::recti((int)(cx - w / 2.f), (int)ty, (int)(cx + w / 2.f + 40), (int)(ty + tam * 0.4f)), SColor((irr::u32)(255 * a), 170, 215, 255));
	}
}

// numero de turno arriba al centro: hexagono obsidian con borde metalico y pulso segun quien juega
void DibujarTurno(bool turno_mio, float latido) {
	const auto& d = mainGame->dInfo;
	const irr::core::recti r = mainGame->Resize(472, 14, 552, 60);
	const float cx = (r.UpperLeftCorner.X + r.LowerRightCorner.X) / 2.f, cy = (r.UpperLeftCorner.Y + r.LowerRightCorner.Y) / 2.f;
	const float tam = (float)r.getHeight() * 1.06f;
	const SColor col = turno_mio ? SColor(255, 255, 194, 52) : SColor(255, 232, 56, 50);
	const SColor aro = turno_mio ? SColor(255, 242, 204, 104) : SColor(255, 232, 108, 96);
	Brillo({ cx, cy }, tam * 2.3f, escala(col, 0.24f + 0.16f * latido));
	Icono(tHex, cx, cy, tam * 1.10f, SColor(248, 13, 15, 24));
	Icono(tHex, cx, cy, tam * 0.92f, Oscuro(col, 0.44f));
	Icono(tHexAro, cx, cy, tam * 1.10f, aro);
	const std::wstring t = Tr(L"TURN", L"TURNO");
	const std::wstring n = std::to_wstring(d.turn);
	const int wt = AnchoTexto(fMini, t), wn = AnchoTexto(fNom, n);
	Texto(fMini, t, irr::core::recti((int)(cx - wt / 2.f), (int)(cy - tam * 0.36f), (int)(cx + wt / 2.f + 2), (int)(cy - tam * 0.02f)),
		  turno_mio ? SColor(255, 248, 232, 186) : SColor(255, 248, 206, 200));
	Texto(fNom, n, irr::core::recti((int)(cx - wn / 2.f), (int)(cy - tam * 0.06f), (int)(cx + wn / 2.f + 2), (int)(cy + tam * 0.4f)), SColor(255, 255, 255, 255));
	RelojTurno(cx, cy, tam);
	DibujarEspera(cx, cy + tam * 0.85f, tam);
}

bool DrawLP() {
	if(!mainGame->dInfo.isInDuel) {
		FinDuelo();
		esperando = false;
		return false;
	}
	TexturasHUD();
	FuentesHUD();
	auto& d = mainGame->dInfo;
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	const float seg = TiempoSegundos();
	const bool turno_mio = (d.turn % 2 && d.isFirst) || (!(d.turn % 2) && !d.isFirst);
	const float latido = 0.5f + 0.5f * std::sin(seg * irr::core::PI * 1.25f);
	const float pulsoCrit = 0.5f + 0.5f * std::sin(seg * irr::core::PI * 3.8f);
	const auto raton = mainGame->device->getCursorControl()->getPosition();
	const bool bloqueaHover = IsSettingsOpen() || IsFileSaveOpen() || InspeccionActiva() ||
							  LogAbierto() || AjustesAbierto() || MusicaAbierta() || HayModalSobrePanelDuelo();

	// numero de dano/curacion: arranca cuando EDOPro empieza a contar
	if(mainGame->lpframe > 0 && lpframe_antes <= 0 && !mainGame->lpcstring.empty() && mainGame->lpplayer >= 0 && mainGame->lpplayer < 2) {
		auto& v = vida[mainGame->lpplayer];
		v.flota = 0;
		v.flota_txt = mainGame->lpcstring;
		v.flota_dano = mainGame->lpcstring[0] == L'-';
	}
	lpframe_antes = mainGame->lpframe;

	// presentacion de las vidas al empezar: primero las tuyas, luego las del rival
	static float intro = -1;
	if(!lp_en_duelo) {
		for(auto& v : vida)
			v = VidaVis{};
		intro = 0;
	}
	lp_en_duelo = true;
	if(intro >= 0) {
		const float antes = intro;
		intro += dt;
		if(antes < 250 && intro >= 250)
			Sonido("vidas");
		if(antes < 1450 && intro >= 1450)
			Sonido("vidas");
		if(intro > 2600)
			intro = -1;
	}

	for(int p = 0; p < 2; ++p) {
		auto& v = vida[p];
		const int lp = std::max(0, d.lp[p]);
		if(!v.max_init && lp > 0) {
			v.max_lp = lp;
			v.max_init = true;
		}
		if(lp > v.max_lp)
			v.max_lp = lp;

		if(intro >= 0) {
			const float k = clamp01((intro - (p == 0 ? 250.f : 1450.f)) / 900.f);
			v.mostrado = lp * easeOutCubic(k);
			v.estela = v.mostrado;
			v.estela_espera = 0.f;
			v.ultimo = lp;
			v.cura = (k > 0.f && k < 1.f) ? 0.55f : 0.f;
		}
		if(v.ultimo < 0)
			v.ultimo = lp;
		if(v.mostrado < 0.f)
			v.mostrado = (float)lp;
		if(v.estela < 0.f)
			v.estela = v.mostrado;

		// el numero baja/sube contando suavemente
		{
			const float dif = (float)lp - v.mostrado;
			const float paso = dif * std::min(1.f, dt / 240.f);
			v.mostrado += std::fabs(paso) < 1.f ? (std::fabs(dif) < 1.f ? dif : (dif > 0.f ? 1.f : -1.f)) : paso;
		}
		if(lp < v.ultimo) {
			v.golpe = 1.f;
			v.estela = std::max(v.estela, (float)v.ultimo);
			v.estela_espera = 320.f;
		} else if(lp > v.ultimo) {
			v.cura = 1.f;
		}
		v.ultimo = lp;
		v.golpe = std::max(0.f, v.golpe - dt / 650.f);
		v.cura = std::max(0.f, v.cura - dt / 900.f);

		// estela retardada de dano en la barra de salud
		if(v.estela > v.mostrado) {
			if(v.estela_espera > 0.f)
				v.estela_espera = std::max(0.f, v.estela_espera - dt);
			else {
				v.estela += (v.mostrado - v.estela) * (1.f - std::exp(-dt / 180.f));
				if(v.estela - v.mostrado < 2.f)
					v.estela = v.mostrado;
			}
		} else {
			v.estela = v.mostrado;
			v.estela_espera = 0.f;
		}

		const bool rival = p == 1;
		const bool es_turno = (p == 0) == turno_mio;
		const SColor col = rival ? SColor(255, 232, 58, 52) : SColor(255, 255, 198, 54);
		const auto& nombres = (p == 0) == (bool)d.isTeam1 ? d.selfnames : d.opponames;
		const size_t actual = std::min<size_t>(d.current_player[p], nombres.empty() ? 0 : nombres.size() - 1);
		const std::wstring nombre = nombres.empty() ? L"" : nombres[actual];

		// Placa superior izquierda (tu) / superior derecha (rival), ligeramente mas estilizada para alojar la barra de LP
		irr::core::recti rBase = rival ? mainGame->Resize(796, 5, 1018, 57) : mainGame->Resize(6, 5, 228, 57);
		v.rect = rBase;
		const bool encima = !bloqueaHover && rBase.isPointInside(raton);
		v.hover += ((encima ? 1.f : 0.f) - v.hover) * (1.f - std::exp(-dt / 85.f));

		irr::core::recti r = rBase;
		const float temblor = v.golpe * v.golpe * (float)mainGame->Resize(0, 0, 6, 0).getWidth();
		r += irr::core::vector2di((irr::s32)(std::sin(seg * 95.f) * temblor), (irr::s32)(std::cos(seg * 138.f) * temblor * 0.55f));
		const float x0 = (float)r.UpperLeftCorner.X, y0 = (float)r.UpperLeftCorner.Y;
		const float x1 = (float)r.LowerRightCorner.X, y1 = (float)r.LowerRightCorner.Y;
		const float h = y1 - y0;
		const float emb = h * 1.02f;
		const float ex = rival ? (x1 - emb * 0.5f) : (x0 + emb * 0.5f);
		const float px0 = rival ? x0 : (x0 + emb * 0.46f);
		const float px1 = rival ? (x1 - emb * 0.46f) : x1;

		const float frac = clamp01(v.mostrado / (float)std::max(1, v.max_lp));
		const float estelaFrac = clamp01(v.estela / (float)std::max(1, v.max_lp));
		const bool crit = (lp > 0 && frac <= 0.25f);
		const float critAmp = crit ? pulsoCrit : 0.f;

		// 1) Placa obsidian redondeada (PillSDF: ultra nitida y compatible con el Bloom del duelo)
		const float rad = std::max(8.f, h * 0.21f);
		const SColor bgTop = MezclarColorLP(SColor(226, 16, 20, 32), SColor(236, 24, 30, 48), v.hover * 0.65f + (es_turno ? 0.15f : 0.f));
		const SColor bgBot = SColor(242, 8, 10, 18);
		SColor rim = MezclarColorLP(SColor(112, 102, 118, 156), escala(col, 0.85f), v.hover * 0.55f);
		if(es_turno)
			rim = MezclarColorLP(rim, col, 0.45f + 0.35f * latido);
		if(crit)
			rim = MezclarColorLP(rim, SColor(255, 255, 62, 54), 0.35f + 0.45f * critAmp);
		if(!PillSDF(px0, y0, px1, y1, bgTop, bgBot, rim, rad, 1.15f, es_turno ? 0.52f : 0.32f, 1.f)) {
			RectV(px0, y0, px1, y1, bgTop, bgBot);
			Contorno(px0, y0, px1 - 1.f, y1 - 1.f, 1.f, rim);
		}

		// Franja superior del nombre + filete luminoso de turno activo
		const float g = std::max(2.f, h * 0.05f);
		const float yn = y0 + h * 0.35f;
		const SColor franjaA(140, 28, 34, 52), franja0(0, 28, 34, 52);
		if(rival) RectH(px0 + rad * 0.35f, y0 + 1.f, px1 - 2.f, yn, franja0, franjaA);
		else RectH(px0 + 2.f, y0 + 1.f, px1 - rad * 0.35f, yn, franjaA, franja0);

		const SColor lc = escala(col, es_turno ? (0.78f + 0.22f * latido) : (0.34f + 0.25f * v.hover));
		if(rival) RectH(px0 + rad * 0.5f, y0, px1 - rad * 0.25f, y0 + g, SColor(0, lc.getRed(), lc.getGreen(), lc.getBlue()), lc);
		else RectH(px0 + rad * 0.25f, y0, px1 - rad * 0.5f, y0 + g, lc, SColor(0, lc.getRed(), lc.getGreen(), lc.getBlue()));
		if(es_turno)
			RectV(px0 + rad * 0.3f, y0 - g * 1.4f, px1 - rad * 0.3f, y0 + g * 2.6f, SColor(0, 0, 0, 0), escala(col, 0.22f * latido), true);

		// Zona segura de contenido (sin meterse debajo del medallon)
		const float padOut = h * 0.14f;
		const float padIn = h * 0.20f;
		const float tx0 = rival ? (px0 + padIn) : (x0 + emb + padOut);
		const float tx1 = rival ? (x1 - emb - padOut) : (px1 - padIn);

		// Micro-badge de efectos activos persistentes (Maxx "C", restricciones de invocacion, etc.)
		const size_t nHints = mainGame->dField.player_desc_hints[p].size();
		float nameX0 = tx0, nameX1 = tx1;
		if(nHints > 0 && fMini) {
			const std::wstring fxTxt = L"FX " + std::to_wstring(nHints);
			const float fxW = std::max(h * 0.62f, (float)AnchoTexto(fMini, fxTxt) + h * 0.24f);
			const float fxH = std::max(12.f, (yn - y0 - g) * 0.86f);
			const float fxY0 = y0 + g + ((yn - y0 - g) - fxH) * 0.5f;
			const float fxY1 = fxY0 + fxH;
			const float fxX0 = rival ? tx0 : (tx1 - fxW);
			const float fxX1 = fxX0 + fxW;
			const SColor fxTop(220, 22, 76, 108), fxBot(230, 14, 48, 74), fxRim(220, 96, 218, 255);
			if(!PillSDF(fxX0, fxY0, fxX1, fxY1, fxTop, fxBot, fxRim, fxH * 0.5f, 1.f, 0.45f, 1.f))
				RectV(fxX0, fxY0, fxX1, fxY1, fxTop, fxBot);
			Texto(fMini, fxTxt, irr::core::recti((int)fxX0, (int)fxY0, (int)fxX1, (int)fxY1), SColor(255, 200, 245, 255), true);
			if(rival) nameX0 = fxX1 + h * 0.10f;
			else nameX1 = fxX0 - h * 0.10f;
		}

		// Nombre recortado con limpieza dentro de la placa
		const int wn = AnchoTexto(fNom, nombre);
		const irr::core::recti rnClip((int)nameX0, (int)(y0 + g * 0.5f), (int)std::max(nameX0 + 1.f, nameX1), (int)(yn + 1.f));
		const int availW = std::max(1, rnClip.getWidth());
		const irr::core::recti rn = rival
			? irr::core::recti((wn <= availW) ? (rnClip.LowerRightCorner.X - wn) : rnClip.UpperLeftCorner.X, rnClip.UpperLeftCorner.Y, rnClip.LowerRightCorner.X, rnClip.LowerRightCorner.Y)
			: rnClip;
		Texto(fNom, nombre, rn, SColor(255, 244, 246, 252), false, &rnClip);

		// 2) Barra de salud LP redondeada con estela retardada de dano
		const float barH = std::max(5.f, h * 0.115f);
		const float barPadBot = std::max(4.f, h * 0.095f);
		const float barY1 = y1 - barPadBot;
		const float barY0 = barY1 - barH;
		const float barW = std::max(24.f, tx1 - tx0);
		const float barRad = barH * 0.5f;

		const SColor trTop(236, 6, 8, 14), trBot(236, 12, 15, 24), trRim(88, 92, 108, 144);
		if(!PillSDF(tx0, barY0, tx1, barY1, trTop, trBot, trRim, barRad, 0.9f, 0.10f, 1.f))
			RectV(tx0, barY0, tx1, barY1, trTop, trBot);

		// Estela retardada (se muestra detras del relleno principal al perder LP)
		if(estelaFrac > frac + 0.002f) {
			const float ew = std::max(barH, barW * estelaFrac);
			const float ex0 = rival ? (tx1 - ew) : tx0;
			const float ex1 = rival ? tx1 : (tx0 + ew);
			const SColor esTop(240, 255, 232, 168), esBot(240, 242, 146, 52);
			if(!PillSDF(ex0, barY0, ex1, barY1, esTop, esBot, SColor(180, 255, 244, 210), barRad, 0.7f, 0.45f, 1.f))
				RectV(ex0, barY0, ex1, barY1, esTop, esBot);
		}

		// Relleno principal de vida con color semantico dinamico
		if(frac > 0.002f) {
			const float fw = std::max(barH, barW * frac);
			const float fx0 = rival ? (tx1 - fw) : tx0;
			const float fx1 = rival ? tx1 : (tx0 + fw);

			SColor fTop = rival ? SColor(255, 248, 92, 78) : SColor(255, 255, 220, 104);
			SColor fBot = rival ? SColor(255, 192, 34, 42) : SColor(255, 218, 146, 28);
			if(frac <= 0.50f && frac > 0.25f) {
				const float tw = 1.f - (frac - 0.25f) / 0.25f;
				fTop = MezclarColorLP(fTop, SColor(255, 255, 166, 62), tw * 0.75f);
				fBot = MezclarColorLP(fBot, SColor(255, 224, 92, 24), tw * 0.75f);
			} else if(crit) {
				fTop = MezclarColorLP(SColor(255, 255, 64, 56), SColor(255, 255, 138, 92), critAmp);
				fBot = MezclarColorLP(SColor(255, 188, 22, 28), SColor(255, 232, 54, 46), critAmp);
			}
			if(v.cura > 0.02f) {
				fTop = MezclarColorLP(fTop, SColor(255, 128, 255, 192), v.cura * 0.78f);
				fBot = MezclarColorLP(fBot, SColor(255, 42, 206, 132), v.cura * 0.78f);
			}
			const SColor fRim = MezclarColorLP(fTop, SColor(255, 255, 250, 230), 0.45f);
			if(!PillSDF(fx0, barY0, fx1, barY1, fTop, fBot, fRim, barRad, 0.8f, 0.62f, 1.f))
				RectV(fx0, barY0, fx1, barY1, fTop, fBot);

			// Destello sutil en la punta activa de la barra
			const float tipX = rival ? fx0 : fx1;
			Brillo({ tipX, (barY0 + barY1) * 0.5f }, barH * 2.6f, escala(fRim, 0.42f + 0.35f * std::max(v.golpe, v.cura)));
		}

		// 3) Numero de LP grande entre la franja del nombre y la barra
		const std::wstring num = std::to_wstring((int)std::lround(v.mostrado));
		const int wl = AnchoTexto(fLP, num), wlp = AnchoTexto(fNom, L"LP");
		SColor cnum(255, 255, 255, 255);
		if(v.golpe > 0.02f)
			cnum = SColor(255, 255, (irr::u32)(255 - 175 * v.golpe), (irr::u32)(255 - 205 * v.golpe));
		else if(v.cura > 0.02f)
			cnum = SColor(255, (irr::u32)(255 - 130 * v.cura), 255, (irr::u32)(255 - 125 * v.cura));
		else if(crit)
			cnum = MezclarColorLP(SColor(255, 255, 224, 214), SColor(255, 255, 136, 118), critAmp);

		const int yl0 = (int)(yn - h * 0.02f);
		const int yl1 = (int)(barY0 - 1.f);
		const int xl = rival ? (int)(tx1 - wl) : (int)(tx0 + wlp + h * 0.13f);
		Texto(fNom, L"LP", irr::core::recti(xl - wlp - (int)(h * 0.13f), yl0 + (int)(h * 0.10f), xl, yl1), SColor(210, 198, 206, 224));
		Texto(fLP, num, irr::core::recti(xl, yl0 - (int)(h * 0.04f), xl + wl + 4, yl1), cnum);

		// Destello suave dentro de la placa redondeada al recibir dano o curarse
		if(v.golpe > 0.02f) {
			const SColor fDmg = escala(SColor(255, 255, 42, 34), v.golpe * 0.34f);
			PillSDF(px0, y0, px1, y1, fDmg, escala(fDmg, 0.55f), escala(SColor(255, 255, 120, 96), v.golpe * 0.75f), rad, 1.4f, 0.25f, 1.f);
		} else if(v.cura > 0.02f) {
			const SColor fHeal = escala(SColor(255, 68, 245, 152), v.cura * 0.24f);
			PillSDF(px0, y0, px1, y1, fHeal, escala(fHeal, 0.5f), escala(SColor(255, 132, 255, 196), v.cura * 0.68f), rad, 1.3f, 0.25f, 1.f);
		}

		// 4) Medallon exterior con halo de turno y pulso critico
		Emblema(ex, (y0 + y1) * 0.5f, emb, rival, nombre, col, es_turno ? (0.55f + 0.45f * latido) : 0.f, v.hover, critAmp);

		// 5) Numero flotante de dano/curacion directo en pantalla (sin caja ni capsula)
		if(v.flota >= 0.f) {
			v.flota += dt;
			const float k = v.flota / 1450.f;
			if(k >= 1.f) {
				v.flota = -1.f;
			} else {
				const float al = k < 0.10f ? (k / 0.10f) : (k > 0.72f ? (1.f - k) / 0.28f : 1.f);
				const float sube = easeOutCubic(std::min(1.f, k * 2.1f)) * h * 0.62f;
				const int wf = AnchoTexto(fLP, v.flota_txt);
				const float fh = h * 0.66f;
				const float fx = rival ? (x1 - emb - h * 0.16f - wf) : (x0 + emb + h * 0.16f);
				const float fy = y1 + h * 0.14f + sube;
				const SColor glowCol = v.flota_dano ? SColor(255, 255, 56, 42) : SColor(255, 72, 245, 142);
				Brillo({ fx + wf * 0.5f, fy + fh * 0.48f }, std::max((float)wf, fh) * 1.15f, escala(glowCol, 0.22f * al));
				const irr::core::recti rTxt((int)fx, (int)fy, (int)(fx + wf + 6), (int)(fy + fh));
				const irr::core::recti rShad2(rTxt.UpperLeftCorner.X + 2, rTxt.UpperLeftCorner.Y + 2, rTxt.LowerRightCorner.X + 2, rTxt.LowerRightCorner.Y + 2);
				const irr::core::recti rShad1(rTxt.UpperLeftCorner.X + 1, rTxt.UpperLeftCorner.Y + 1, rTxt.LowerRightCorner.X + 1, rTxt.LowerRightCorner.Y + 1);
				Texto(fLP, v.flota_txt, rShad2, SColor((irr::u32)(185 * al), 6, 6, 10));
				Texto(fLP, v.flota_txt, rShad1, SColor((irr::u32)(220 * al), 10, 8, 14));
				const SColor cf = v.flota_dano ? SColor((irr::u32)(255 * al), 255, 86, 66) : SColor((irr::u32)(255 * al), 96, 255, 148);
				Texto(fLP, v.flota_txt, rTxt, cf);
			}
		}
	}
	DibujarTurno(turno_mio, latido);
	return true;
}

// Tooltip Glassmorphism al pasar el raton sobre las placas reales de LP (nombre completo, LP, tiempo y efectos activos)
void DibujarTooltipLP() {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || !lp_en_duelo)
		return;
	if(IsSettingsOpen() || IsFileSaveOpen() || InspeccionActiva() ||
	   LogAbierto() || AjustesAbierto() || MusicaAbierta() || HayModalSobrePanelDuelo())
		return;

	int activo = -1;
	float mejorA = 0.03f;
	for(int p = 0; p < 2; ++p) {
		if(vida[p].hover > mejorA) {
			mejorA = vida[p].hover;
			activo = p;
		}
	}
	if(activo < 0)
		return;

	FuentesHUD();
	FuentesPanel();
	auto* fTitle = fNom ? fNom : fPan;
	auto* fBody = fMini ? fMini : fTexto;
	if(!fTitle || !fBody)
		return;

	const auto& d = g->dInfo;
	const bool rival = activo == 1;
	const auto& v = vida[activo];
	const auto& nombres = (activo == 0) == (bool)d.isTeam1 ? d.selfnames : d.opponames;
	const size_t idxAct = std::min<size_t>(d.current_player[activo], nombres.empty() ? 0 : nombres.size() - 1);
	const std::wstring nombre = nombres.empty() ? Tr(L"Player", L"Jugador") : nombres[idxAct];

	const bool espectador = d.isReplay || d.player_type >= 7;
	const std::wstring rol = espectador
		? (rival ? Tr(L"P2", L"J2") : Tr(L"P1", L"J1"))
		: (rival ? Tr(L"OPPONENT", L"RIVAL") : Tr(L"YOU", L"TÚ"));

	const int lp = std::max(0, d.lp[activo]);
	const int maxLp = std::max(1, v.max_lp);
	const int pct = std::clamp((int)std::lround((float)lp * 100.f / (float)maxLp), 0, 100);
	std::wstring sub = FormatearLP(lp) + L" / " + FormatearLP(maxLp) + L" LP  (" + std::to_wstring(pct) + L"%)";
	if(!d.isReplay && !d.isSingleMode && d.player_type < 7 && d.time_limit > 0)
		sub += L"   ·   " + std::to_wstring(d.time_left[activo]) + L"s";

	// Equipo en modo Tag/Relay si hay mas de un jugador en el bando
	std::wstring equipo;
	if(nombres.size() > 1) {
		equipo = Tr(L"Team: ", L"Equipo: ");
		for(size_t i = 0; i < nombres.size(); ++i) {
			if(i > 0) equipo += L", ";
			equipo += nombres[i];
		}
	}

	const auto scr = g->driver->getScreenSize();
	const float s = std::max(0.75f, (float)scr.Height / 640.f);
	const float padX = 12.f * s;
	const float padY = 10.f * s;
	const float maxBoxW = std::min(340.f * s, (float)scr.Width * 0.34f);

	const float chipW = (float)AnchoTexto(fBody, rol) + 14.f * s;
	const float chipH = 17.f * s;
	const float titleW = chipW + 8.f * s + (float)AnchoTexto(fTitle, nombre);
	const float subW = (float)AnchoTexto(fBody, sub);

	// Envolver efectos activos persistentes (si existen)
	std::vector<std::wstring> hintLines;
	const float wrapW = maxBoxW - padX * 2.f - 10.f * s;
	for(const auto& hint : g->dField.player_desc_hints[activo]) {
		const auto desc = gDataManager->GetDesc(hint.first, d.compat_mode);
		if(desc.empty())
			continue;
		const auto wrapped = Envolver(fBody, std::wstring(L"• ") + std::wstring(desc.data(), desc.size()), (int)wrapW);
		for(const auto& line : wrapped)
			hintLines.push_back(line);
	}
	std::vector<std::wstring> teamLines;
	if(!equipo.empty())
		teamLines = Envolver(fBody, equipo, (int)(maxBoxW - padX * 2.f));

	float contentW = std::max(titleW, subW);
	for(const auto& l : teamLines)
		contentW = std::max(contentW, (float)AnchoTexto(fBody, l));
	for(const auto& l : hintLines)
		contentW = std::max(contentW, (float)AnchoTexto(fBody, l));
	const float boxW = std::clamp(contentW + padX * 2.f, 190.f * s, maxBoxW);

	const float titleH = std::max(chipH, 20.f * s);
	const float lineH = 16.f * s;
	float boxH = padY * 2.f + titleH + 5.f * s + lineH;
	if(!teamLines.empty())
		boxH += 4.f * s + (float)teamLines.size() * lineH;
	if(!hintLines.empty())
		boxH += 10.f * s + lineH + 2.f * s + (float)hintLines.size() * lineH;

	float bx0 = rival ? ((float)v.rect.LowerRightCorner.X - boxW) : (float)v.rect.UpperLeftCorner.X;
	float by0 = (float)v.rect.LowerRightCorner.Y + 7.f * s;
	bx0 = std::clamp(bx0, 8.f * s, std::max(8.f * s, (float)scr.Width - boxW - 8.f * s));
	by0 = std::clamp(by0, 8.f * s, std::max(8.f * s, (float)scr.Height - boxH - 8.f * s));
	const float bx1 = bx0 + boxW, by1 = by0 + boxH;

	const float a = easeOutCubic(clamp01(mejorA));
	const SColor accent = rival ? SColor(255, 236, 78, 68) : SColor(255, 250, 204, 72);
	const SColor rim = MezclarColorLP(SColor(150, 124, 140, 184), accent, 0.55f);
	if(!PanelVidrio(bx0, by0, bx1, by1, SColor(224, 15, 19, 32), SColor(240, 9, 12, 22), rim, 10.f, a, 0.65f)) {
		RectV(bx0, by0, bx1, by1, escala(SColor(235, 14, 18, 30), a), escala(SColor(245, 9, 12, 20), a));
		Contorno(bx0, by0, bx1 - 1.f, by1 - 1.f, 1.f, escala(rim, a));
	}

	float curY = by0 + padY;
	// Fila 1: Chip de rol + nombre completo
	const SColor cTop = rival ? SColor(220, 132, 34, 38) : SColor(220, 134, 98, 28);
	const SColor cBot = rival ? SColor(232, 86, 20, 24) : SColor(232, 88, 62, 16);
	const float chipY0 = curY + (titleH - chipH) * 0.5f;
	if(!PillSDF(bx0 + padX, chipY0, bx0 + padX + chipW, chipY0 + chipH, cTop, cBot, accent, chipH * 0.48f, 1.f, 0.4f, a))
		RectV(bx0 + padX, chipY0, bx0 + padX + chipW, chipY0 + chipH, escala(cTop, a), escala(cBot, a));
	Texto(fBody, rol, irr::core::recti((int)(bx0 + padX), (int)chipY0, (int)(bx0 + padX + chipW), (int)(chipY0 + chipH)),
		  escala(SColor(255, 255, 246, 224), a), true);

	const irr::core::recti rName((int)(bx0 + padX + chipW + 8.f * s), (int)curY, (int)(bx1 - padX), (int)(curY + titleH));
	Texto(fTitle, nombre, rName, escala(SColor(255, 248, 250, 255), a), false, &rName);
	curY += titleH + 5.f * s;

	// Fila 2: LP exacto + porcentaje + reloj
	Texto(fBody, sub, irr::core::recti((int)(bx0 + padX), (int)curY, (int)(bx1 - padX), (int)(curY + lineH)),
		  escala(SColor(238, 214, 222, 240), a));
	curY += lineH;

	// Fila opcional: equipo en Tag/Relay
	if(!teamLines.empty()) {
		curY += 4.f * s;
		for(const auto& l : teamLines) {
			Texto(fBody, l, irr::core::recti((int)(bx0 + padX), (int)curY, (int)(bx1 - padX), (int)(curY + lineH)),
				  escala(SColor(215, 178, 190, 216), a));
			curY += lineH;
		}
	}

	// Seccion opcional: efectos persistentes activos en el jugador
	if(!hintLines.empty()) {
		curY += 5.f * s;
		Linea(bx0 + padX, curY, bx1 - padX, curY, 1.f, escala(SColor(90, 128, 152, 198), a));
		curY += 5.f * s;
		Texto(fBody, Tr(L"Active effects", L"Efectos activos"),
			  irr::core::recti((int)(bx0 + padX), (int)curY, (int)(bx1 - padX), (int)(curY + lineH)),
			  escala(SColor(255, 118, 224, 255), a));
		curY += lineH + 2.f * s;
		for(const auto& l : hintLines) {
			Texto(fBody, l, irr::core::recti((int)(bx0 + padX + 4.f * s), (int)curY, (int)(bx1 - padX), (int)(curY + lineH)),
				  escala(SColor(242, 232, 238, 248), a));
			curY += lineH;
		}
	}
}

bool Badge(const wchar_t* texto, size_t largo, int x, int y) {
	if(!mainGame->dInfo.isInDuel)
		return false;
	TexturasHUD();
	FuentesHUD();
	const std::wstring s(texto, largo);
	const auto dim = fPan->getDimensionustring(irr::core::ustring(s.c_str()));
	const float pw = dim.Width / 2.f + dim.Height * 0.5f, ph = dim.Height / 2.f + 1;
	const float x0 = x - pw, x1 = x + pw, y0 = y - ph, y1 = y + ph;
	RectV(x0, y0, x1, y1, SColor(200, 10, 12, 18), SColor(200, 4, 5, 8));
	Contorno(x0, y0, x1, y1, 1, SColor(120, 200, 205, 215));
	Texto(fPan, s, irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1), SColor(255, 245, 245, 250), true);
	return true;
}

int ArcoMovimiento(ClientCard* pcard, uint32_t desde, uint32_t hasta, uint32_t posicion) {
	// desactivado: del cementerio al campo se usa el mismo movimiento que de la mano (con su aro)
	if(true || gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp || !pcard)
		return 0;
	if(!(hasta & LOCATION_MZONE) || !(posicion & POS_FACEUP))
		return 0;
	if(!(desde & (LOCATION_GRAVE | LOCATION_REMOVED | LOCATION_HAND | LOCATION_DECK)))
		return 0;
	// las que tendran la presentacion grande no hacen arco (ya tienen su caida)
	if(const auto* dc = gDataManager->GetCardData(pcard->code)) {
		if(dc->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK))
			return 0;
		if((int)(dc->level & 0xff) >= ((desde & LOCATION_HAND) ? 5 : 7))
			return 0;
	}
	const int frames = 28;
	arcos[pcard] = frames * 1000.f / 60.f;
	if(_wgetenv(L"FINO_LOG"))
		if(FILE* f = _wfopen(_wgetenv(L"FINO_LOG"), L"a")) {
			fprintf(f, "inicio arco %lld\n", (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
			fclose(f);
		}
	return frames;
}

float ArcoAltura(const ClientCard* pcard, float restante_ms) {
	if(arcos.empty())
		return 0;
	auto it = arcos.find(pcard);
	if(it == arcos.end())
		return 0;
	const float p = 1 - restante_ms / it->second;
	if(p >= 1 || restante_ms <= 0) {
		arcos.erase(it);
		return 0;
	}
	const auto ia = alturas.find(pcard);
	if(ia != alturas.end())
		return std::sin(irr::core::PI * clamp01(p)) * ia->second; // viaje: arco parejo
	// sube rapido, flota un instante y cae acelerando (peso)
	return std::sin(irr::core::PI * std::pow(clamp01(p), 0.62f)) * 1.7f;
}

namespace {
void DibujarEstela();
void DibujarSombraCargaAtaque();
void DibujarVinetaGolpeDirecto(float dt);
void AvanzarAtaque(float dt);
void ReiniciarAtaque();
}
void FlechaAtaque(irr::core::vector3df desde, irr::core::vector3df hasta, float k, float alfa);
void ExplosionEn(irr::core::vector3df pos, float tam_rel, float retraso);
// antes de las cartas: aura de las cartas poderosas
// aura de los monstruos fuertes: se dibuja debajo de las cartas (desde DibujarTablero) para no teñirlas
void AurasCampo() {
	if(!mainGame->dInfo.isInDuel || mainGame->dInfo.isCatchingUp)
		return;
	DibujarSombraCargaAtaque();
	DibujarPortalInvocacion3D();
	const float seg = reloj / 1000.f;
	for(int p = 0; p < 2; ++p) {
		for(int i = 0; i < 7; ++i) {
			ClientCard* pc = mainGame->dField.mzone[p][i];
			if(!pc || !pc->code || !(pc->position & POS_FACEUP) || pc->is_moving || HidesCard(pc))
				continue;
			// fuertes: del Extra, ritual, de sacrificio (nivel 5+) o ATK 2500+
			// el tipo de la carta en el campo no siempre viene cargado: se toma de la base de datos
			const auto* dc = gDataManager->GetCardData(pc->code);
			const uint32_t tipo = pc->type ? pc->type : (dc ? dc->type : 0);
			const uint32_t nivel = std::max<uint32_t>(pc->level, dc ? (dc->level & 0xff) : 0);
			const bool extra = tipo & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK | TYPE_RITUAL);
			const bool fuerte = extra || (!(tipo & (TYPE_XYZ | TYPE_LINK)) && nivel >= 5) || pc->attack >= 2500;
			if(!fuerte)
				continue;
			vector2df c[4];
			if(!EsquinasCampo(pc, c))
				continue;
			const vector2df m = Centro(c);
			const float alto = std::fabs(c[2].Y - c[0].Y) + std::fabs(c[1].X - c[0].X) * 0.5f + 1;
			const SColor col = ColorAura(tipo);
			const float r = 0.5f + 0.5f * std::sin(seg * 2.2f + i * 0.9f + p * 2.f);
			vector2df a[4];
			for(int k = 0; k < 4; ++k)
				a[k] = m + (c[k] - m) * 1.35f;
			Quad(tAura, a, escala(col, 0.65f + 0.35f * r), true);
			// segundo halo mas ancho y suave
			vector2df a2[4];
			for(int k = 0; k < 4; ++k)
				a2[k] = m + (c[k] - m) * 1.75f;
			Quad(tAura, a2, escala(col, 0.22f + 0.15f * r), true);
			if(_wgetenv(L"FINO_DEPURA")) {
				static float ult = 0;
				if(reloj - ult > 3000) {
					ult = reloj;
					if(FILE* f = _wfopen(_wgetenv(L"FINO_DEPURA"), L"a")) {
						fprintf(f, "aura code=%u tipo=%x m=(%.0f,%.0f) alto=%.0f\n", pc->code, tipo, m.X, m.Y, alto);
						fclose(f);
					}
				}
			}
			for(int k = 0; k < 6; ++k) {
				const float semilla = std::fmod((k * 0.618f + i * 0.31f + p * 0.17f) * 7.13f, 1.f);
				const float fase = std::fmod(seg / 1.8f + k / 6.f + semilla, 1.f);
				const vector2df pos(m.X + (semilla - 0.5f) * alto * 0.7f + std::sin(seg * 2 + k) * alto * 0.04f,
									m.Y + alto * 0.35f - fase * alto * 0.9f);
				Brillo(pos, alto * 0.09f, escala(col, std::sin(fase * irr::core::PI)));
			}
		}
	}
}

void DibujarMarcasCartas();
void DibujarPrincipiosCampo();
void DrawAuras() {
	DibujarPrincipiosCampo();
	DibujarEstela();
	DibujarMarcasCartas();
	DibujarAnimCampo();
	if(!mainGame->dInfo.isInDuel || mainGame->dInfo.isCatchingUp)
		return;
	TexturasHUD();
	if(_wgetenv(L"FINO_DEPURA")) {
		static float ult2 = 0;
		if(reloj - ult2 > 3000) {
			ult2 = reloj;
			if(FILE* f = _wfopen(_wgetenv(L"FINO_DEPURA"), L"a")) {
				for(int p = 0; p < 2; ++p)
					for(auto pc : mainGame->dField.mzone[p])
						if(pc) fprintf(f, "carta p=%d code=%u pos=%x mov=%d tipo=%x niv=%u atk=%d oculta=%d\n", p, pc->code, pc->position, (int)pc->is_moving, pc->type, pc->level, pc->attack, (int)HidesCard(pc));
				fclose(f);
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Panel lateral estilo Master Duel (reemplaza por completo el de EDOPro)
// ---------------------------------------------------------------------------
irr::video::ITexture* tEspada = nullptr;
irr::video::ITexture* tEscudo = nullptr;
irr::gui::CGUITTFont* fTexto = nullptr;

namespace {
bool panel_aplicado = false;
bool vis_img = false, vis_infos = false;
// tamanos originales del panel de EDOPro (se devuelven al salir del duelo)
irr::core::recti rect_infos, rect_log, rect_chat, rect_sistema;
float fuentesPanelH = 0;

struct PanelEstado {
	uint32_t code = 0;
	float aparecer = 0;      // 0..1 animacion de entrada
	float scroll = 0, scroll_obj = 0;
	RichCardTextCache rich_text;
	irr::core::recti caja;   // ultima caja dibujada (para la rueda)
	irr::core::recti scroll_track;
	float scroll_view_h = 0.f;
	float line_h = 16.f;
	float max_scroll = 0;
	bool dragging_scroll = false;
};
PanelEstado P;
} // namespace

void TexturasPanel() {
	if(tEspada)
		return;
	auto driver = mainGame->driver;
	tEspada = CrearTextura(driver, "fino_espada", 64, 64, [](float x, float y) {
		// hoja en diagonal (de abajo-izq a arriba-der) con guarda
		const float u = (x - y) * 0.7071f, v = (x + y) * 0.7071f; // u: a lo largo, v: ancho
		float hoja = (u > -0.35f && u < 0.85f) ? 1 - suave(0.07f, 0.12f, std::fabs(v) + std::max(0.f, u - 0.7f) * 0.6f) : 0;
		float guarda = (std::fabs(u + 0.38f) < 0.06f && std::fabs(v) < 0.32f) ? 1.f : 0.f;
		float mango = (u > -0.8f && u < -0.38f && std::fabs(v) < 0.06f) ? 1.f : 0.f;
		return clamp01(hoja + guarda + mango);
	});
	tEscudo = CrearTextura(driver, "fino_escudo", 64, 64, [](float x, float y) {
		float lim = y < 0.1f ? 0.62f : 0.62f * (0.85f - y) / 0.75f;
		if(y < -0.72f || lim <= 0)
			return 0.f;
		const float borde = 1 - suave(lim - 0.06f, lim, std::fabs(x));
		const float dentro = 1 - suave(lim - 0.2f, lim - 0.14f, std::fabs(x));
		return clamp01(borde * (1 - dentro * 0.55f) * (y > -0.6f ? 1.f : 1 - suave(-0.72f, -0.62f, -y)));
	});
}

void FuentesPanel() {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	if(fTexto && std::fabs(H - fuentesPanelH) < 1)
		return;
	fuentesPanelH = H;
	fTexto = Fuente(BuscarFuenteSistema(EstiloFuente::SEMIBOLD), H * 0.0185f);
}

std::vector<std::wstring> Envolver(irr::gui::CGUITTFont* f, const std::wstring& texto, int ancho) {
	std::vector<std::wstring> out;
	std::wstring linea, palabra;
	auto medir = [&](const std::wstring& s) { return AnchoTexto(f, s); };
	auto cerrar_palabra = [&]() {
		if(palabra.empty())
			return;
		const std::wstring prueba = linea.empty() ? palabra : linea + L" " + palabra;
		if(medir(prueba) <= ancho || linea.empty()) {
			linea = prueba;
		} else {
			out.push_back(linea);
			linea = palabra;
		}
		palabra.clear();
	};
	for(wchar_t ch : texto) {
		if(ch == L'\r')
			continue;
		if(ch == L'\n') {
			cerrar_palabra();
			out.push_back(linea);
			linea.clear();
		} else if(ch == L' ' || ch == L'\t') {
			cerrar_palabra();
		} else {
			palabra.push_back(ch);
		}
	}
	cerrar_palabra();
	if(!linea.empty())
		out.push_back(linea);
	return out;
}

namespace {
void PrepararControles(bool duelo) {
	auto g = mainGame;
	if(duelo) {
		if(!panel_aplicado) {
			vis_img = g->wCardImg->isVisible();
			vis_infos = g->wInfos->isVisible();
			rect_infos = g->wInfos->getRelativePosition();
			rect_log = g->lstLog->getRelativePosition();
			rect_chat = g->lstChat->getRelativePosition();
			rect_sistema = g->tabSystem->getRelativePosition();
			panel_aplicado = true;
		}
		if(g->wCardImg->isVisible())
			g->wCardImg->setVisible(false);
		const bool abierta = PestanaAbierta(true);
		if(g->wInfos->isVisible() != abierta)
			g->wInfos->setVisible(abierta);
		if(abierta) {
			// registro, chat y ajustes: a la derecha, del mismo tamano que el panel de la carta
			const irr::core::recti R = g->Resize(784, 56, 982, 444);
			if(g->wInfos->getRelativePosition() != R)
				g->wInfos->setRelativePosition(R);
			auto Llenar = [&](irr::gui::IGUIElement* el) {
				if(!el || !el->getParent())
					return;
				const auto t = el->getParent()->getRelativePosition().getSize();
				const irr::core::recti r(4, 4, (irr::s32)t.Width - 4, (irr::s32)t.Height - 4);
				if(el->getRelativePosition() != r)
					el->setRelativePosition(r);
			};
			Llenar(g->lstLog);
			Llenar(g->lstChat);
			Llenar(g->tabSystem);
		}
	} else if(panel_aplicado) {
		PestanaAbierta(false);
		panel_aplicado = false;
		g->wInfos->setRelativePosition(rect_infos);
		g->lstLog->setRelativePosition(rect_log);
		g->lstChat->setRelativePosition(rect_chat);
		g->tabSystem->setRelativePosition(rect_sistema);
		// la visibilidad la decide EDOPro al cerrar el duelo (si se repone aqui, el panel queda pegado en el menu)
		(void)vis_img;
		(void)vis_infos;
	}
}
} // namespace

// Multiidioma compartido por toda la capa Fino/Ultra: Espanol si locale empieza con "es", Ingles como fallback
bool EsEspanol() {
	if(!gGameConfig)
		return false;
	const auto& loc = gGameConfig->locale;
	if(loc.size() >= 2) {
		const unsigned char c0 = (unsigned char)loc[0];
		const unsigned char c1 = (unsigned char)loc[1];
		if((c0 == 'e' || c0 == 'E') && (c1 == 's' || c1 == 'S'))
			return true;
	}
	return false;
}

bool PanelVidrio(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, SColor borde, float radioBase, float a, float brillo) {
	if(!mainGame || !mainGame->driver)
		return false;
	const float s = (float)mainGame->driver->getScreenSize().Height / 640.f;
	const bool realBlur = !gGameConfig || gGameConfig->ultra_glass_blur;
	shaders::GlassStyle gs;
	gs.tintTop = realBlur ? arriba : SColor(std::min<irr::u32>(244u, arriba.getAlpha() + 56u), arriba.getRed(), arriba.getGreen(), arriba.getBlue());
	gs.tintBottom = realBlur ? abajo : SColor(std::min<irr::u32>(250u, abajo.getAlpha() + 36u), abajo.getRed(), abajo.getGreen(), abajo.getBlue());
	gs.borderColor = borde;
	gs.cornerRadius = radioBase * s;
	gs.borderWidth = std::max(1.f, 1.15f * s);
	gs.highlightStrength = realBlur ? brillo : (brillo * 0.55f);
	gs.blurMix = realBlur ? 1.0f : 0.f;
	gs.vibrancy = realBlur ? 1.18f : 1.0f;
	gs.alpha = a;
	return shaders::DrawGlassPanel(mainGame->driver, x0, y0, x1, y1, gs);
}

// Rectangulo redondeado SDF por shader sin muestrear backdrop (ideal para botones/chips dentro de paneles de vidrio)
bool PillSDF(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, SColor borde, float radioPx, float bordePx, float brillo, float a) {
	if(!mainGame || !mainGame->driver)
		return false;
	shaders::GlassStyle gs;
	gs.tintTop = arriba;
	gs.tintBottom = abajo;
	gs.borderColor = borde;
	gs.cornerRadius = radioPx;
	gs.borderWidth = bordePx;
	gs.highlightStrength = brillo;
	gs.blurMix = 0.f;
	gs.vibrancy = 1.f;
	gs.alpha = a;
	return shaders::DrawGlassPanel(mainGame->driver, x0, y0, x1, y1, gs);
}

void FondoPanel(float x0, float y0, float x1, float y1, float a) {
	if(PanelVidrio(x0, y0, x1, y1, SColor(174, 18, 22, 32), SColor(208, 9, 11, 18), SColor(175, 216, 174, 72), 8.f, a, 0.92f))
		return;
	RectV(x0, y0, x1, y1, SColor((irr::u32)(240 * a), 32, 32, 35), SColor((irr::u32)(240 * a), 12, 12, 14));
	Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(150 * a), 200, 160, 60));
	const float e = (x1 - x0) * 0.06f, g = 2;
	const SColor c((irr::u32)(230 * a), 205, 210, 220);
	Linea(x0, y1 - g, x0 + e, y1 - g, g, c);
	Linea(x0, y1 - e, x0, y1 - g, g, c);
	Linea(x1 - e - g, y1 - g, x1 - g, y1 - g, g, c);
	Linea(x1 - g, y1 - e, x1 - g, y1 - g, g, c);
}

void PintarPillRect(const irr::core::recti& rect, const std::wstring& label, SColor accent, bool primary, bool active, bool hover) {
	const float x0 = (float)rect.UpperLeftCorner.X, y0 = (float)rect.UpperLeftCorner.Y;
	const float x1 = (float)rect.LowerRightCorner.X, y1 = (float)rect.LowerRightCorner.Y;
	const float h = y1 - y0;
	if(x1 <= x0 || h <= 0.f)
		return;
	const float s = (mainGame && mainGame->driver) ? ((float)mainGame->driver->getScreenSize().Height / 640.f) : 1.f;
	const float radio = std::min(8.5f * s, h * 0.42f);

	SColor top, bot, brd, txt;
	float shine = 0.25f;
	if(primary) {
		top = hover ? SColor(255, 252, 214, 108) : SColor(242, 236, 188, 74);
		bot = hover ? SColor(255, 218, 168, 52) : SColor(246, 184, 134, 38);
		brd = SColor(255, 255, 238, 170);
		txt = SColor(255, 22, 17, 8);
		shine = hover ? 0.68f : 0.56f;
	} else if(active) {
		top = SColor(224, (irr::u32)(26 + accent.getRed() * 0.34f), (irr::u32)(30 + accent.getGreen() * 0.34f), (irr::u32)(42 + accent.getBlue() * 0.34f));
		bot = SColor(238, (irr::u32)(15 + accent.getRed() * 0.20f), (irr::u32)(17 + accent.getGreen() * 0.20f), (irr::u32)(26 + accent.getBlue() * 0.20f));
		brd = SColor(240, accent.getRed(), accent.getGreen(), accent.getBlue());
		txt = SColor(255, 255, 248, 226);
		shine = 0.52f;
	} else if(hover) {
		top = SColor(208, 38, 46, 68);
		bot = SColor(224, 24, 30, 46);
		brd = SColor(220, accent.getRed(), accent.getGreen(), accent.getBlue());
		txt = SColor(255, 248, 250, 255);
		shine = 0.42f;
	} else {
		top = SColor(156, 20, 25, 40);
		bot = SColor(180, 13, 17, 29);
		brd = SColor(88, 136, 154, 188);
		txt = SColor(232, 218, 226, 242);
		shine = 0.24f;
	}

	if(!PillSDF(x0, y0, x1, y1, top, bot, brd, radio, std::max(1.f, s), shine, 1.f)) {
		RectV(x0, y0, x1, y1, top, bot);
		if(primary || active)
			RectV(x0 + 1, y0 + 1, x1 - 1, y0 + h * 0.38f, SColor(45, 255, 255, 255), SColor(0, 255, 255, 255));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, brd);
	}
	if(fMini) {
		const irr::core::recti tr(rect.UpperLeftCorner.X + 6, rect.UpperLeftCorner.Y, rect.LowerRightCorner.X - 6, rect.LowerRightCorner.Y);
		Texto(fMini, label, tr, txt, true, &tr);
	}
}

// true si el punto cae sobre el panel de la carta (a la izquierda) o sobre los paneles/ajustes de Fino
bool SobrePanelCarta(int x, int y) {
	if(IsSettingsOpen() || IsFileSaveOpen())
		return true;
	if(panel_aplicado && P.code && P.caja.isPointInside({ x, y }))
		return true;
	return SobrePanelesDuelo(x, y);
}

bool Rueda(float delta, int x, int y) {
	if(!panel_aplicado || !P.code || !P.caja.isPointInside({ x, y }))
		return false;
	const float d = std::max(-2.5f, std::min(2.5f, delta));
	const float lh = P.line_h > 4.f ? P.line_h : 16.f;
	const float maxStep = P.scroll_view_h > 20.f ? P.scroll_view_h * 0.45f : lh * 4.f;
	const float paso = std::min(lh * 2.2f, maxStep);
	P.scroll_obj = std::min(std::max(P.scroll_obj - d * paso, 0.f), P.max_scroll);
	return true;
}

bool PanelMouseEvento(const irr::SEvent& ev) {
	if(!panel_aplicado || !P.code || P.max_scroll <= 0.f || ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	auto AplicarDrag = [&](int my) {
		const float sy0 = (float)P.scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)P.scroll_track.getHeight());
		const float total = P.scroll_view_h + P.max_scroll;
		const float h = std::max(20.f, th * (P.scroll_view_h / std::max(1.f, total)));
		const float usable = std::max(1.f, th - h);
		const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - h * 0.5f) / usable));
		P.scroll = P.scroll_obj = frac * P.max_scroll;
	};
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP && P.dragging_scroll) {
		P.dragging_scroll = false;
		return true;
	}
	if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED && P.dragging_scroll) {
		if(!ev.MouseInput.isLeftPressed()) {
			P.dragging_scroll = false;
			return false;
		}
		AplicarDrag(p.Y);
		return true;
	}
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN && P.scroll_track.isPointInside(p)) {
		P.dragging_scroll = true;
		AplicarDrag(p.Y);
		return true;
	}
	return false;
}

void DrawPanel() {
	BeginCardTextTooltipFrame();
	auto g = mainGame;
	const bool duelo = g->dInfo.isInDuel && !g->is_building;
	PrepararControles(duelo);
	if(!duelo)
		return;
	TexturasHUD();
	TexturasPanel();
	FuentesHUD();
	FuentesPanel();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const uint32_t code = g->showingcard;
	if(code != P.code) {
		P.code = code;
		P.aparecer = 0;
		P.scroll = P.scroll_obj = 0;
		P.dragging_scroll = false;
		P.rich_text.Invalidate();
	}
	if(!code)
		return;
	P.aparecer = std::min(1.f, P.aparecer + dt / 160.f);
	if(P.dragging_scroll)
		P.scroll = P.scroll_obj;
	else
		P.scroll += (P.scroll_obj - P.scroll) * std::min(1.f, dt / 80.f);
	const float a = easeOutCubic(P.aparecer);
	// caja del panel (en coordenadas base 1024x640)
	// a la izquierda, centrado en vertical y mas chico (como la columna de botones de la derecha)
	irr::core::recti R = g->Resize(6, 150, 180, 490);
	R += irr::core::vector2di((irr::s32)(-(1 - a) * R.getWidth() * 0.12f), 0);
	P.caja = R;
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;
	const float W = X1 - X0;
	FondoPanel(X0, Y0, X1, Y1, a);
	const auto* cd = gDataManager->GetCardData(code);
	const uint32_t tipo = cd ? cd->type : 0;
	const SColor marco = ColorMarco(tipo);
	auto alfa = [&](SColor c) { return SColor((irr::u32)(c.getAlpha() * a), c.getRed(), c.getGreen(), c.getBlue()); };
	// ---- cabecera
	const float hh = W * 0.115f;
	RectH(X0 + 1, Y0 + 1, X1 - 1, Y0 + hh, alfa(marco), alfa(Oscuro(marco, 0.55f)));
	RectV(X0 + 1, Y0 + 1, X1 - 1, Y0 + hh * 0.45f, SColor((irr::u32)(55 * a), 255, 255, 255), SColor(0, 255, 255, 255));
	Linea(X0 + 1, Y0 + hh, X1 - 1, Y0 + hh, 1, SColor((irr::u32)(120 * a), 0, 0, 0));
	const float disco = hh * 1.05f;
	const irr::core::recti rcab((int)(X0 + W * 0.04f), (int)Y0, (int)(X1 - disco - W * 0.03f), (int)(Y0 + hh));
	auto tmp_code = code;
	if(cd && cd->IsInArtworkOffsetRange())
		tmp_code = cd->alias;
	const auto nomv = gDataManager->GetName(tmp_code);
	const std::wstring nom(nomv.data(), nomv.size());
	auto fcab = AnchoTexto(fNom, nom) > rcab.getWidth() ? fPan : fNom;
	Texto(fcab, nom, rcab, alfa(SColor(255, 255, 255, 255)), false, &rcab);
	{
		const float cx = X1 - disco * 0.62f, cy = Y0 + hh * 0.5f;
		const SColor ca = (tipo & TYPE_SPELL) ? SColor(255, 20, 150, 130) : (tipo & TYPE_TRAP) ? SColor(255, 180, 40, 120) : ColorAtributo(cd ? cd->attribute : 0);
		const char* na = NombreAtributo(tipo, cd ? cd->attribute : 0);
		if(auto tm = na ? TexFino(std::string("info/") + na) : nullptr)
			MedallaInfo(tm, cx, cy, disco * 1.15f, a);
		else if(!DibujarAtributo(tipo, cd ? cd->attribute : 0, cx, cy, disco * 1.1f, a)) {
		Icono(tDisco, cx, cy, disco, alfa(SColor(255, 235, 238, 245)));
		Icono(tDisco, cx, cy, disco * 0.82f, alfa(ca));
		Icono(tDisco, cx, cy - disco * 0.12f, disco * 0.55f, escala(SColor(255, 255, 255, 255), 0.18f * a), true);
		std::wstring letra = L"?";
		if(cd) {
			const std::wstring n = (tipo & TYPE_MONSTER) ? gDataManager->FormatAttribute(cd->attribute) : gDataManager->FormatType(tipo & (TYPE_SPELL | TYPE_TRAP));
			if(!n.empty())
				letra = std::wstring(1, n[0]);
		}
		const int wl = AnchoTexto(fPan, letra);
		Texto(fPan, letra, irr::core::recti((int)(cx - wl / 2.f), (int)(cy - disco / 2), (int)(cx + wl / 2.f + 2), (int)(cy + disco / 2)), alfa(SColor(255, 255, 255, 255)));
		}
	}
	// ---- imagen de la carta
	const float ax0 = X0 + W * 0.045f, ay0 = Y0 + hh + W * 0.045f;
	const float aw = W * 0.40f, ah = aw * CARD_IMG_HEIGHT_F / CARD_IMG_WIDTH_F;
	{
		auto tex = g->imageManager.GetTextureCard(code, imgType::ART);
		CartaPanel3D(1, tex, ax0, ay0, aw, ah, code, a, true, 1.f, true);
	}
	// ---- filas de datos
	if(cd) {
		const float fx = ax0 + aw + W * 0.05f, paso = W * 0.125f, ic = W * 0.095f;
		float fy = ay0 + W * 0.01f;
		auto Fila = [&](SColor fondo, irr::video::ITexture* t2, SColor c2, const std::wstring& s, SColor ctxt, int celda = -1, bool emblema = false, irr::video::ITexture* med = nullptr) {
			const float cy = fy + paso * 0.5f;
			if(med) {
				MedallaInfo(med, fx + ic / 2, cy, ic * 1.2f, a);
			} else if(emblema) {
				// nivel / rango: emblema completo (disco rojo o negro con estrella dorada)
				IconoAtlas(celda, fx + ic / 2, cy, ic * 1.12f, alfa(SColor(255, 255, 255, 255)));
			} else {
				Icono(tDisco, fx + ic / 2, cy, ic, alfa(SColor(255, 215, 218, 225)));
				Icono(tDisco, fx + ic / 2, cy, ic * 0.82f, alfa(fondo));
				if(t2)
					Icono(t2, fx + ic / 2, cy, ic * 0.62f, alfa(c2));
				if(celda >= 0)
					IconoAtlas(celda, fx + ic / 2, cy, ic * 0.6f, alfa(c2));
			}
			const irr::core::recti rt((int)(fx + ic * 1.35f), (int)(cy - paso / 2), (int)(X1 - W * 0.02f), (int)(cy + paso / 2));
			auto fu = AnchoTexto(fPan, s) > rt.getWidth() ? fMini : fPan;
			Texto(fu, s, rt, alfa(ctxt), false, &rt);
			fy += paso;
		};
		auto num = [](int32_t v) { return v < 0 ? std::wstring(L"?") : std::to_wstring(v); };
		const SColor blanco(255, 255, 255, 255), gris(255, 60, 62, 72);
		if(tipo & TYPE_MONSTER) {
			const int nivel = (int)(cd->level & 0xff);
			if(tipo & TYPE_LINK)
				Fila(SColor(255, 30, 90, 175), nullptr, 0, L"LINK-" + std::to_wstring(nivel), blanco, -1, false, TexFino("info/link"));
			else if(tipo & TYPE_XYZ)
				Fila(0, nullptr, 0, std::to_wstring(nivel), blanco, 41, true, TexFino("info/rango"));
			else
				Fila(0, nullptr, 0, std::to_wstring(nivel), blanco, 40, true, TexFino("info/nivel"));
			Fila(gris, nullptr, SColor(255, 235, 235, 240), gDataManager->FormatRace(cd->race), blanco, CeldaRaza(cd->race), false,
				CeldaRaza(cd->race) >= 0 && CeldaRaza(cd->race) < 25 ? TexFino(std::string("tipos/") + NOMBRES_TIPO[CeldaRaza(cd->race)]) : nullptr);
			Fila(gris, tEspada, SColor(255, 235, 235, 240), num(cd->attack), blanco, -1, false, TexFino("info/atk"));
			if(!(tipo & TYPE_LINK))
				Fila(gris, tEscudo, SColor(255, 235, 235, 240), num(cd->defense), blanco, -1, false, TexFino("info/def"));
			if(tipo & TYPE_PENDULUM)
				Fila(SColor(255, 30, 150, 130), nullptr, 0, std::to_wstring(cd->lscale) + L" / " + std::to_wstring(cd->rscale), blanco, -1, false, TexFino("info/escala"));
		} else {
			std::wstring t = gDataManager->FormatType(tipo);
			for(auto& ch : t)
				if(ch == L'|')
					ch = L' ';
			Fila((tipo & TYPE_SPELL) ? SColor(255, 20, 150, 130) : SColor(255, 180, 40, 120), nullptr, 0, t, blanco, -1, false,
				TexFino((tipo & TYPE_SPELL) ? "info/magica" : "info/trampa"));
		}
	}
	// ---- franja [Raza/Tipo/Efecto]
	const float by0 = ay0 + ah + W * 0.04f, by1 = by0 + W * 0.105f;
	{
		std::wstring franja;
		if(cd) {
			std::wstring t = gDataManager->FormatType(tipo & ~TYPE_MONSTER);
			for(auto& ch : t)
				if(ch == L'|')
					ch = L'/';
			franja = (tipo & TYPE_MONSTER) ? L"[" + gDataManager->FormatRace(cd->race) + (t.empty() ? L"" : L"/" + t) + L"]" : L"[" + t + L"]";
		}
		RectH(X0 + 1, by0, X1 - 1, by1, alfa(Oscuro(marco, 0.95f)), alfa(Oscuro(marco, 0.35f)));
		RectV(X0 + 1, by0, X1 - 1, by0 + (by1 - by0) * 0.4f, SColor((irr::u32)(45 * a), 255, 255, 255), SColor(0, 255, 255, 255));
		const irr::core::recti rb((int)(X0 + W * 0.04f), (int)by0, (int)(X1 - 2), (int)by1);
		auto fu = AnchoTexto(fPan, franja) > rb.getWidth() ? fMini : fPan;
		Texto(fu, franja, rb, alfa(SColor(255, 255, 222, 140)), false, &rb);
	}
	// ---- texto del efecto (con palabras clave resaltadas, tooltips y rueda del raton)
	const irr::core::recti rt((int)(X0 + W * 0.05f), (int)(by1 + W * 0.035f), (int)(X1 - W * 0.07f), (int)(Y1 - W * 0.09f));
	const auto txtv = gDataManager->GetText(code);
	const std::wstring txt(txtv.data(), txtv.size());
	float total = 0.f, lhF = 16.f;
	PrepareRichCardText(P.rich_text, fTexto, code, txt, rt.getWidth(), 1.08f, total, lhF);
	P.line_h = lhF;
	P.scroll_view_h = (float)rt.getHeight();
	P.max_scroll = std::max(0.f, total - rt.getHeight());
	P.scroll_obj = std::min(P.scroll_obj, P.max_scroll);
	const auto mposPanel = g->device->getCursorControl()->getPosition();
	auto visModal = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	const bool veloModal = visModal(g->wQuery) || visModal(g->wOptions) || visModal(g->wHand) ||
						   visModal(g->wFTSelect) || visModal(g->wMessage);
	const bool allowKwHover = !IsSettingsOpen() && !IsFileSaveOpen() && !InspeccionActiva() &&
							  !ChatCapturandoTeclado() && !P.dragging_scroll && !veloModal &&
							  !SobrePanelesDuelo(mposPanel.X, mposPanel.Y);
	DrawRichCardText(P.rich_text, fTexto, rt, P.caja, P.scroll, a, SColor(255, 240, 242, 248), lhF, allowKwHover);
	// barra de desplazamiento interactiva (clic/arrastre con mouse)
	if(P.max_scroll > 0) {
		const float sx = X1 - W * 0.045f, sy0 = (float)rt.UpperLeftCorner.Y, sy1 = (float)rt.LowerRightCorner.Y;
		const float pad = std::max(6.f, W * 0.035f);
		P.scroll_track = irr::core::recti((int)(sx - pad), (int)sy0, (int)(sx + pad), (int)sy1);
		const auto mpos = g->device->getCursorControl()->getPosition();
		const bool sbHov = P.dragging_scroll || P.scroll_track.isPointInside(mpos);
		const float halfW = sbHov ? std::max(2.5f, g->Scale(2.5f)) : std::max(1.5f, g->Scale(1.5f));
		const float th = sy1 - sy0;
		const float h = std::max(20.f, th * (rt.getHeight() / std::max(1.f, total)));
		const float pos = sy0 + (th - h) * (P.scroll / P.max_scroll);
		RectV(sx - halfW, sy0, sx + halfW, sy1, SColor((irr::u32)((sbHov ? 95 : 60) * a), 185, 195, 215), SColor((irr::u32)((sbHov ? 95 : 60) * a), 185, 195, 215));
		RectV(sx - halfW, pos, sx + halfW, pos + h,
			  sbHov ? SColor((irr::u32)(245 * a), 248, 212, 104) : SColor((irr::u32)(220 * a), 232, 192, 92),
			  sbHov ? SColor((irr::u32)(245 * a), 214, 166, 56) : SColor((irr::u32)(220 * a), 192, 148, 52));
	} else {
		P.scroll_track = irr::core::recti(0, 0, 0, 0);
		P.dragging_scroll = false;
	}
	// ---- codigo chiquito abajo
	{
		const std::wstring s = epro::format(L"{:08}", tmp_code);
		const irr::core::recti rr((int)(X0 + W * 0.05f), (int)(Y1 - W * 0.085f), (int)(X1 - W * 0.05f), (int)(Y1 - 3));
		Texto(fMini, s, rr, alfa(SColor(255, 120, 128, 150)), false, &rr);
	}
}

void RegistrarArco(const ClientCard* c, float ms, float alto) {
	if(alto > 0) {
		arcos[c] = ms;
		alturas[c] = alto;
	} else {
		arcos.erase(c);
		alturas.erase(c);
	}
}

void LimpiarArco(const ClientCard* c) {
	arcos.erase(c);
	alturas.erase(c);
}

// despues de la interfaz: solo avanza el reloj del HUD
void DrawHUD() {
	if(!mainGame->dInfo.isInDuel) {
		ReiniciarAtaque();
		FinDuelo();
	}
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	reloj += dt;
	AvanzarAtaque(dt);
	DibujarVinetaGolpeDirecto(dt);
	DibujarChatDuelo(dt);
	DibujarLogDuelo(dt);
	DibujarAjustesDuelo(dt);
	DibujarAnim2D();
	DibujarDestellos();
	DibujarPeligros();
	DibujarSelectores();
	DibujarCartel(dt);
	DibujarManos(dt);
	if(mainGame->is_building)
		DrawDeckOverlay();
	DrawServerOverlay();
	if(_wgetenv(L"FINO_VER_MANOS")) { // prueba: repite el choque (piedra contra tijera)
		static float tt = 0;
		tt = std::fmod(tt + dt * 0.06f, 80.f);
		if(tt < 60)
			ChoqueManos(1u | (0u << 16), tt);
	}
	DibujarPosicion3D();
	DibujarInfo3D();
	DibujarInspeccion();
	if(!InspeccionActiva()) {
		DibujarTooltipLP();
		DrawCardTextTooltip();
	}
}

// ---------------------------------------------------------------------------
// Ataque 3D estilo Master Duel: camara dinamica 3D, reticulo 3D de fijacion,
// levantamiento + bank/pitch 3D, embestida curva con fantasmas 3D, hit-stop,
// tajo diagonal gigante, anillo 3D en el suelo y retroceso 3D violento del defensor
// ---------------------------------------------------------------------------
namespace {
struct Ataque {
	ClientCard* carta = nullptr;
	ClientCard* objetivo = nullptr;
	irr::core::vector3df origen, destino;
	float t = -1.f, dur = 1080.f;
	bool directo = false, golpe = false, despego = false;
	bool rival = false;        // true si ataca el oponente
	bool pesado = false;       // ATK >= 2500
	bool fuerte = false;       // ATK >= 3000
	int32_t atk = 0;
	float tajo_t = -1.f;       // reloj del tajo luminoso + anillo 3D en impacto (ms)
	float tajo_ang = -0.58f;   // angulo diagonal del tajo principal
	float curve_dir = 1.f;     // lado del arco lateral de la embestida (+1 / -1)
	float vineta_t = -1.f;     // destello carmesi en bordes al recibir ataque directo
};
constexpr float AT_SUBE = 360.f;      // levantamiento 3D + carga + fijacion de reticulo
constexpr float AT_CHOQUE = 560.f;    // embestida curva 3D con fantasmas de estela
constexpr float AT_HITSTOP = 635.f;   // 75ms hit-stop fisico en el instante del golpe
constexpr float AT_VUELVE = 770.f;    // rebote tras el impacto
constexpr float AT_RECOIL_DUR = 560.f; // retroceso 3D violento de la carta defensora
Ataque A;

void ReiniciarAtaque() {
	A = Ataque{};
}

// Rotacion Rodrigues en espacio de mundo alrededor de un eje unitario
irr::core::vector3df RotarEjeMundo(const irr::core::vector3df& v, const irr::core::vector3df& u, float ang) {
	if(std::fabs(ang) < 1e-5f)
		return v;
	const float c = std::cos(ang), s = std::sin(ang);
	return v * c + u.crossProduct(v) * s + u * (u.dotProduct(v) * (1.f - c));
}

// Aplica escala local (sx, sy), rotacion en espacio de mundo (yaw sobre +Z, pitch sobre eje lateral, roll sobre dir)
// y desplazamiento mundial 'off' sobre la matriz column-major de Irrlicht (m16)
void AplicarTransformMundo3D(float* m16, const irr::core::vector3df& dir, const irr::core::vector3df& side,
							 float yaw, float pitch, float roll, float sx, float sy, const irr::core::vector3df& off) {
	const irr::core::vector3df up(0.f, 0.f, 1.f);
	irr::core::vector3df cols[3] = {
		{ m16[0] * sx, m16[1] * sx, m16[2] * sx },
		{ m16[4] * sy, m16[5] * sy, m16[6] * sy },
		{ m16[8],      m16[9],      m16[10]     }
	};
	for(int i = 0; i < 3; ++i) {
		if(std::fabs(yaw) > 1e-5f)
			cols[i] = RotarEjeMundo(cols[i], up, yaw);
		if(std::fabs(pitch) > 1e-5f)
			cols[i] = RotarEjeMundo(cols[i], side, pitch);
		if(std::fabs(roll) > 1e-5f)
			cols[i] = RotarEjeMundo(cols[i], dir, roll);
	}
	m16[0] = cols[0].X; m16[1] = cols[0].Y; m16[2]  = cols[0].Z;
	m16[4] = cols[1].X; m16[5] = cols[1].Y; m16[6]  = cols[1].Z;
	m16[8] = cols[2].X; m16[9] = cols[2].Y; m16[10] = cols[2].Z;
	m16[12] += off.X;   m16[13] += off.Y;   m16[14] += off.Z;
}

void EjesAtaque(irr::core::vector3df& dir, irr::core::vector3df& side, float& dist) {
	irr::core::vector3df d = A.destino - A.origen;
	d.Z = 0.f;
	dist = d.getLength();
	if(dist < 0.01f) {
		dir = irr::core::vector3df(0.f, A.rival ? 1.f : -1.f, 0.f);
		dist = 0.01f;
	} else {
		dir = d / dist;
	}
	side = dir.crossProduct(irr::core::vector3df(0.f, 0.f, 1.f));
	if(side.getLengthSQ() < 1e-6f)
		side = irr::core::vector3df(-1.f, 0.f, 0.f);
	else
		side.normalize();
}

// Camara dinamica 3D de batalla estilo Master Duel: se acerca e inclina ligeramente durante la embestida y regresa suave
bool CalcularCamaraAtaque(const irr::core::vector3df& basePos, const irr::core::vector3df& baseObj,
						  irr::core::vector3df& offPos, irr::core::vector3df& offObj, irr::core::vector3df& offUp) {
	if(!A.carta || A.t < 0.f || A.t >= A.dur)
		return false;
	const float t = A.t;
	// Envolvente cinematografica: sube en carga, pico en impacto, vuelve suavemente
	float env = 0.f;
	if(t < AT_SUBE)
		env = easeOutCubic(clamp01(t / AT_SUBE)) * 0.72f;
	else if(t < AT_CHOQUE)
		env = 0.72f + 0.28f * std::pow(clamp01((t - AT_SUBE) / (AT_CHOQUE - AT_SUBE)), 1.8f);
	else if(t < AT_VUELVE)
		env = 1.f;
	else {
		const float u = clamp01((t - AT_VUELVE) / std::max(1.f, A.dur - AT_VUELVE));
		env = 1.f - (u < 0.5f ? 4.f * u * u * u : 1.f - std::pow(-2.f * u + 2.f, 3.f) * 0.5f);
	}
	if(env <= 0.002f)
		return false;

	const float zoomMag = (A.directo || A.fuerte) ? 0.18f : (A.pesado ? 0.15f : 0.12f);
	const irr::core::vector3df midBattle = (A.origen * 0.45f + A.destino * 0.55f);
	const irr::core::vector3df focus = (t >= AT_SUBE)
		? (midBattle + (A.destino - midBattle) * clamp01((t - AT_SUBE) / (AT_CHOQUE - AT_SUBE)) * 0.45f)
		: (A.origen * 0.65f + A.destino * 0.35f);

	const irr::core::vector3df toTarget = (baseObj - basePos);
	// Al recibir un ataque directo del rival, la camara retrocede un poco al golpearse
	float hitKick = 0.f;
	if(A.directo && A.rival && t >= AT_CHOQUE) {
		const float u = clamp01((t - AT_CHOQUE) / 380.f);
		hitKick = std::sin(irr::core::PI * std::pow(u, 0.55f)) * 0.95f;
	}

	const bool topdown = gGameConfig && gGameConfig->topdown_view;
	offPos = toTarget * (zoomMag * env) - toTarget * (hitKick * 0.10f);
	if(!topdown) {
		// Bajar un poco la camara en Z durante el ataque exagera la perspectiva 3D sobre el tablero
		offPos.Z -= 1.05f * env;
		offPos.X += (focus.X - baseObj.X) * 0.30f * env;
		offUp = irr::core::vector3df(A.curve_dir * 0.048f * env, 0.f, 0.f);
	}
	offObj = (focus - baseObj) * (0.34f * env);
	offObj.Z += (A.directo && A.rival) ? (0.45f * env) : (0.18f * env);
	return true;
}

struct PoseAtaque3D {
	irr::core::vector3df off{ 0.f, 0.f, 0.f };
	float pitch = 0.f; // >0 levanta el borde frontal (+Z); <0 clava en picada (-Z)
	float yaw = 0.f;   // giro hacia el objetivo
	float roll = 0.f;  // inclinacion lateral 3D (bank) que hace inconfundible la perspectiva
	float sx = 1.f, sy = 1.f;
};

PoseAtaque3D CalcularPoseAtacanteEn(float t) {
	PoseAtaque3D P{};
	irr::core::vector3df dir, side;
	float dist = 0.f;
	EjesAtaque(dir, side, dist);

	// Yaw desde el frente en reposo de la carta hacia la direccion de ataque
	const irr::core::vector2df fwd0(0.f, A.rival ? 1.f : -1.f);
	const float crossZ = fwd0.X * dir.Y - fwd0.Y * dir.X;
	const float dotXY = fwd0.X * dir.X + fwd0.Y * dir.Y;
	const float maxYaw = std::clamp(std::atan2(crossZ, dotXY), -0.78f, 0.78f);

	const float llegar = A.directo ? std::max(0.5f, dist - 0.15f) : std::max(0.f, dist - 0.58f);
	const float backDist = (A.pesado || A.directo) ? 0.78f : 0.62f;
	const float liftPeak = (A.directo && A.rival) ? 2.45f : ((A.pesado || A.directo) ? 2.50f : 2.15f);
	// Angulos verificados contra el rayo de camara (P0: side=-X -> +pitch mira a camara; P1: side=+X -> -pitch mira a camara)
	// para mantener siempre el frente de la carta 100% visible sin backface-culling
	const float pitchUp = A.rival
		? 0.22f                                          // P1: inclina atras +12.5 deg (sigue visible de frente)
		: ((A.pesado || A.directo) ? 0.96f : 0.86f);     // P0: se yergue +49..+55 deg hacia la camara
	const float pitchDive = A.rival
		? (A.directo ? -0.96f : -0.78f)                  // P1: cae agresivo mirando directo a tu camara (-45/-55 deg)
		: -0.26f;                                        // P0: picada de -65..-70 deg desde el wind-up manteniendo frente visible
	const float pitchRebound = A.rival ? -0.32f : 0.34f;
	const float bankUp = A.curve_dir * 0.44f;            // ~25 deg bank lateral 3D al cargar
	const float bankDive = -A.curve_dir * 0.40f;         // ~-23 deg contra-bank 3D al tajar
	const float scalePeak = (A.directo && A.rival) ? 1.48f : ((A.pesado || A.directo) ? 1.32f : 1.24f);
	const float zImpact = (A.directo && A.rival) ? 3.35f : (A.directo ? 1.05f : 0.62f);

	const irr::core::vector3df atras = dir * (-backDist) + side * (A.curve_dir * 0.34f);
	const irr::core::vector3df golpe = dir * llegar;

	if(t < AT_SUBE) {
		// Fase 1: levantamiento alto 3D + retroceso en diagonal + bank lateral + pitch fuerte
		const float u = clamp01(t / AT_SUBE);
		const float k = easeOutBack(u * 0.92f) / easeOutBack(0.92f);
		P.off = atras * k + irr::core::vector3df(0.f, 0.f, liftPeak * easeOutCubic(u));
		P.pitch = pitchUp * easeOutCubic(u);
		P.yaw = maxYaw * easeOutCubic(u);
		P.roll = bankUp * easeOutCubic(u);
		P.sx = P.sy = 1.f + (scalePeak - 1.f) * easeOutCubic(u);
		return P;
	}
	if(t < AT_CHOQUE) {
		// Fase 2: embestida en arco curvo lateral 3D + clavado frontal + contra-bank
		const float u = clamp01((t - AT_SUBE) / (AT_CHOQUE - AT_SUBE));
		const float k = std::pow(u, 2.35f);
		const float swoopSide = std::sin(irr::core::PI * u) * A.curve_dir * 0.68f;
		const float arcZ = ((A.directo && A.rival) ? 0.55f : 0.95f) * std::sin(irr::core::PI * u);
		P.off = atras + (golpe - atras) * k + side * swoopSide + irr::core::vector3df(0.f, 0.f, liftPeak + (zImpact - liftPeak) * k + arcZ);
		const float diveBlend = std::pow(u, 1.55f);
		P.pitch = pitchUp + (pitchDive - pitchUp) * diveBlend;
		P.yaw = maxYaw;
		P.roll = bankUp + (bankDive - bankUp) * diveBlend;
		const float stretch = std::sin(irr::core::PI * u) * 0.12f;
		const float sc = scalePeak + ((A.directo && A.rival) ? 0.14f * k : 0.f);
		P.sx = sc * (1.f - stretch * 0.55f);
		P.sy = sc * (1.f + stretch);
		return P;
	}
	if(t < AT_HITSTOP) {
		// Fase 3a: hit-stop fisico de 75ms con vibracion de choque
		const float u = (t - AT_CHOQUE) / (AT_HITSTOP - AT_CHOQUE);
		const float vib = std::sin(u * irr::core::PI * 7.f) * 0.055f;
		P.off = golpe + side * vib + irr::core::vector3df(0.f, 0.f, zImpact);
		P.pitch = pitchDive;
		P.yaw = maxYaw;
		P.roll = bankDive;
		P.sx = scalePeak * 1.08f;
		P.sy = scalePeak * 0.93f;
		return P;
	}
	if(t < AT_VUELVE) {
		// Fase 3b: rebote elastico hacia atras
		const float u = clamp01((t - AT_HITSTOP) / (AT_VUELVE - AT_HITSTOP));
		const float k = easeOutCubic(u);
		P.off = golpe - dir * (0.48f * k) + irr::core::vector3df(0.f, 0.f, zImpact + 0.55f * std::sin(irr::core::PI * u));
		P.pitch = pitchDive * (1.f - k) + pitchRebound * k;
		P.yaw = maxYaw * (1.f - 0.3f * k);
		P.roll = bankDive * (1.f - k);
		P.sx = P.sy = 1.f + (scalePeak - 1.f) * (1.f - 0.45f * k);
		return P;
	}
	// Fase 4: regreso en arco elegante y aterrizaje amortiguado
	const float u = clamp01((t - AT_VUELVE) / std::max(1.f, A.dur - AT_VUELVE));
	const float e = (u < 0.5f) ? (4.f * u * u * u) : (1.f - std::pow(-2.f * u + 2.f, 3.f) * 0.5f);
	const irr::core::vector3df startPos = golpe - dir * 0.48f;
	const float hopZ = 0.42f * std::sin(irr::core::PI * u);
	P.off = startPos * (1.f - e) + irr::core::vector3df(0.f, 0.f, zImpact * (1.f - e) + hopZ);
	P.pitch = pitchRebound * (1.f - e);
	P.yaw = maxYaw * 0.70f * (1.f - e);
	P.roll = 0.f;
	const float landCushion = (u > 0.82f) ? (std::sin((u - 0.82f) / 0.18f * irr::core::PI) * 0.06f) : 0.f;
	const float sc = 1.f + (scalePeak - 1.f) * 0.55f * (1.f - e);
	P.sx = sc * (1.f + landCushion);
	P.sy = sc * (1.f - landCushion * 0.8f);
	return P;
}

irr::core::vector3df OffsetAtaque(float t) {
	return CalcularPoseAtacanteEn(t).off;
}

// Reaccion fisica 3D violenta e inconfundible de la carta defensora al recibir el impacto
bool CalcularPoseDefensor(PoseAtaque3D& P) {
	if(!A.objetivo || A.t < AT_CHOQUE)
		return false;
	const float td = A.t - AT_CHOQUE;
	if(td >= AT_RECOIL_DUR)
		return false;
	irr::core::vector3df dir, side;
	float dist = 0.f;
	EjesAtaque(dir, side, dist);

	const float u = clamp01(td / AT_RECOIL_DUR);
	const float fuerza = A.fuerte ? 1.38f : (A.pesado ? 1.18f : 0.96f);

	// Empuje contundente hacia atras + salto alto 3D + rebote amortiguado al caer
	const float pushEnv = (u < 0.15f) ? easeOutCubic(u / 0.15f) : std::exp(-(u - 0.15f) * 3.8f);
	const float vib = std::exp(-u * 5.8f) * std::sin(u * irr::core::PI * 7.f);
	const float hopZ = std::sin(irr::core::PI * std::pow(u, 0.65f)) * 1.15f * fuerza;

	P.off = dir * (0.95f * fuerza * pushEnv) + side * (0.14f * fuerza * vib) + irr::core::vector3df(0.f, 0.f, hopZ);
	// Pitch orientado hacia la camara (~41 deg): la carta vuela y se inclina en 3D sin voltear el dorso hacia la camara
	const float pitchSign = A.rival ? -1.f : 1.f;
	P.pitch = pitchSign * 0.72f * fuerza * pushEnv * (0.84f + 0.16f * std::cos(u * irr::core::PI * 3.5f));
	P.roll = A.curve_dir * 0.46f * fuerza * std::exp(-u * 3.2f) * std::sin(u * irr::core::PI * 2.5f);
	P.yaw = A.curve_dir * 0.16f * fuerza * pushEnv;
	const float sq = std::exp(-u * 6.f) * std::cos(u * irr::core::PI * 5.f) * 0.09f * fuerza;
	P.sx = 1.f + sq;
	P.sy = 1.f - sq;
	return true;
}

// Anillo 3D real proyectado en perspectiva sobre el plano del tablero (Z = zPlane)
void DibujarAnillo3DTablero(const irr::core::vector3df& centro, float rInt, float rExt, float rotAng, SColor col, bool sumar = true) {
	constexpr int SEG = 28;
	const float step = irr::core::PI * 2.f / (float)SEG;
	for(int i = 0; i < SEG; ++i) {
		const float a0 = rotAng + i * step;
		const float a1 = rotAng + (i + 1) * step;
		const vector2df q[4] = {
			Pantalla(centro + irr::core::vector3df(std::cos(a0) * rExt, std::sin(a0) * rExt, 0.f)),
			Pantalla(centro + irr::core::vector3df(std::cos(a1) * rExt, std::sin(a1) * rExt, 0.f)),
			Pantalla(centro + irr::core::vector3df(std::cos(a0) * rInt, std::sin(a0) * rInt, 0.f)),
			Pantalla(centro + irr::core::vector3df(std::cos(a1) * rInt, std::sin(a1) * rInt, 0.f))
		};
		Quad(tBlanco, q, col, sumar);
	}
}

// Reticulo 3D de fijacion sobre la casilla objetivo + linea laser energetica (reemplaza la vieja flecha plana)
void DibujarReticuloObjetivo3D(float prog, float alfa, SColor col) {
	if(alfa <= 0.01f)
		return;
	const float seg = TiempoSegundos();
	const irr::core::vector3df dst(A.destino.X, A.destino.Y, 0.04f);
	const irr::core::vector3df org(A.origen.X, A.origen.Y, 0.06f);
	const float lock = easeOutCubic(clamp01(prog));
	const float rBase = 0.62f + (1.f - lock) * 0.55f;

	// Dos anillos 3D contrarrotando en perspectiva sobre el objetivo
	DibujarAnillo3DTablero(dst, rBase * 0.88f, rBase, seg * 2.8f, escala(col, 0.78f * alfa), true);
	DibujarAnillo3DTablero(dst, rBase * 0.54f, rBase * 0.62f, -seg * 4.2f, escala(SColor(255, 255, 245, 210), 0.62f * alfa), true);

	// 4 marcas cardinales 3D apuntando hacia el centro del objetivo
	for(int k = 0; k < 4; ++k) {
		const float ang = seg * 2.8f + k * (irr::core::PI * 0.5f);
		const irr::core::vector3df u(std::cos(ang), std::sin(ang), 0.f);
		const irr::core::vector3df s(-u.Y, u.X, 0.f);
		const float r0 = rBase * 0.72f, r1 = rBase * 1.18f, hw = 0.055f;
		const vector2df q[4] = {
			Pantalla(dst + u * r0 - s * hw), Pantalla(dst + u * r0 + s * hw),
			Pantalla(dst + u * r1 - s * hw), Pantalla(dst + u * r1 + s * hw)
		};
		Quad(tBlanco, q, escala(SColor(255, 255, 244, 200), 0.85f * alfa), true);
	}

	// Haz energetico fino 3D conectando origen -> objetivo durante el lock-on
	const vector2df p0 = Pantalla(org);
	const vector2df p1 = Pantalla(org + (dst - org) * lock);
	const vector2df d = p1 - p0;
	const float len = d.getLength();
	if(len > 4.f) {
		const vector2df n(-d.Y / len, d.X / len);
		const float H = (float)mainGame->driver->getScreenSize().Height;
		const float wOut = H * 0.0085f, wIn = H * 0.0032f;
		const vector2df qOut[4] = { p0 + n * wOut, p1 + n * wOut, p0 - n * wOut, p1 - n * wOut };
		const vector2df qIn[4] = { p0 + n * wIn, p1 + n * wIn, p0 - n * wIn, p1 - n * wIn };
		Quad(tBlanco, qOut, escala(col, 0.42f * alfa), true);
		Quad(tBlanco, qIn, escala(SColor(255, 255, 250, 232), 0.80f * alfa), true);
	}
}

// Dibuja un tajo luminoso afilado estilo Master Duel (nucleo blanco incandescente + halo)
void DibujarTajoUnaHoja(vector2df centro, float largo, float grosor, float ang, float prog, SColor haloCol, float alfa) {
	if(alfa <= 0.01f || largo <= 2.f)
		return;
	const vector2df u(std::cos(ang), std::sin(ang));
	const vector2df n(-u.Y, u.X);
	const float halfL = largo * 0.5f * (0.20f + 0.80f * easeOutCubic(std::min(1.f, prog * 4.2f)));
	const float sweep = (prog - 0.22f) * largo * 0.24f;
	const vector2df pMid = centro + u * sweep;
	const vector2df p0 = pMid - u * halfL;
	const vector2df p1 = pMid + u * halfL;

	auto dibujarRombo = [&](float w, SColor colCenter, SColor colTip) {
		const vector2df qA[4] = { p0, pMid + n * w, pMid - n * w, p1 };
		const SColor cols[4] = { colTip, colCenter, colCenter, colTip };
		Quad4(tBlanco, qA, cols, true);
	};

	const SColor tip0(0, haloCol.getRed(), haloCol.getGreen(), haloCol.getBlue());
	dibujarRombo(grosor * 2.4f, escala(haloCol, 0.72f * alfa), tip0);
	dibujarRombo(grosor * 0.92f, escala(SColor(255, 255, 254, 244), 0.98f * alfa), SColor(0, 255, 254, 244));
}

void DibujarSombraCargaAtaque() {
	if(!A.carta || A.t < 0.f)
		return;
	const PoseAtaque3D P = CalcularPoseAtacanteEn(A.t);
	const float z = P.off.Z;
	const irr::core::vector3df suelo(A.origen.X + P.off.X, A.origen.Y + P.off.Y, 0.015f);
	const float H = (float)mainGame->driver->getScreenSize().Height;

	// Sombra proyectada en el tablero que se separa visiblemente al elevarse la carta en 3D
	if(z > 0.05f) {
		const vector2df pSombra = Pantalla(suelo);
		const float sAlfa = clamp01(z / 0.7f) * 0.62f;
		const float sTam = H * (0.125f + z * 0.028f);
		Icono(tDisco, pSombra.X, pSombra.Y, sTam, SColor((irr::u32)(255 * sAlfa), 3, 4, 9), false);
	}

	// Anillo de carga 3D en el suelo bajo el atacante + reticulo 3D sobre el objetivo
	if(A.t < AT_CHOQUE + 120.f) {
		const float fadeOut = (A.t > AT_SUBE) ? (1.f - clamp01((A.t - AT_SUBE) / (AT_CHOQUE + 120.f - AT_SUBE))) : 1.f;
		const float chargeP = clamp01(A.t / AT_SUBE);
		const SColor cRing = A.rival
			? SColor(255, 248, 76, 68)
			: (A.fuerte ? SColor(255, 255, 148, 48) : SColor(255, 255, 212, 82));

		if(chargeP * fadeOut > 0.02f) {
			const irr::core::vector3df org(A.origen.X, A.origen.Y, 0.03f);
			const float rC = 0.52f + 0.48f * easeOutCubic(chargeP);
			DibujarAnillo3DTablero(org, rC * 0.82f, rC, TiempoSegundos() * 3.2f, escala(cRing, 0.72f * fadeOut), true);
		}
		DibujarReticuloObjetivo3D(A.t / (AT_SUBE * 0.72f), fadeOut, cRing);
	}

	// Anillo 3D expansivo real sobre el tablero al momento del impacto
	if(A.tajo_t >= 0.f) {
		const float p = clamp01(A.tajo_t / 420.f);
		const float al = (1.f - p) * (1.f - p);
		const SColor cImp = A.rival
			? SColor(255, 255, 86, 72)
			: (A.fuerte ? SColor(255, 255, 156, 52) : SColor(255, 255, 218, 96));
		const irr::core::vector3df dst(A.destino.X, A.destino.Y, 0.05f);
		const float rMax = (A.directo || A.fuerte) ? 2.65f : (A.pesado ? 2.15f : 1.70f);
		const float rExt = 0.35f + rMax * easeOutCubic(p);
		const float rInt = std::max(0.1f, rExt - (0.34f * (1.f - p * 0.65f)));
		DibujarAnillo3DTablero(dst, rInt, rExt, p * 1.4f, escala(cImp, 0.88f * al), true);
		if(p < 0.7f) {
			const float p2 = p / 0.7f;
			const float r2 = 0.25f + rMax * 0.65f * easeOutCubic(p2);
			DibujarAnillo3DTablero(dst, std::max(0.05f, r2 - 0.16f), r2, -p2 * 2.f, escala(SColor(255, 255, 250, 224), 0.75f * (1.f - p2)), true);
		}
	}
}

void DibujarVinetaGolpeDirecto(float dt) {
	if(A.vineta_t < 0.f)
		return;
	A.vineta_t += dt;
	const float durV = 480.f;
	if(A.vineta_t >= durV) {
		A.vineta_t = -1.f;
		return;
	}
	const float k = A.vineta_t / durV;
	const float al = (k < 0.12f) ? (k / 0.12f) : std::pow(1.f - (k - 0.12f) / 0.88f, 1.5f);
	const auto sz = mainGame->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float bw = W * 0.15f, bh = H * 0.16f;
	const SColor cEdge = escala(SColor(205, 232, 26, 34), al);
	const SColor cZero(0, 232, 26, 34);
	RectV(0.f, 0.f, W, bh, cEdge, cZero);
	RectV(0.f, H - bh, W, H, cZero, cEdge);
	RectH(0.f, 0.f, bw, H, cEdge, cZero);
	RectH(W - bw, 0.f, W, H, cZero, cEdge);
}

void AvanzarAtaque(float dt) {
	if(!A.carta || A.t < 0.f)
		return;
	A.t += dt;
	if(!A.despego && A.t >= AT_SUBE) {
		A.despego = true;
		SonidoUltra("attack_whoosh", 80.f);
	}
	if(A.tajo_t >= 0.f) {
		A.tajo_t += dt;
		if(A.tajo_t > 440.f)
			A.tajo_t = -1.f;
	}
	if(!A.golpe && A.t >= AT_CHOQUE) {
		A.golpe = true;
		A.tajo_t = 0.f;
		SonidoUltra((A.directo || A.fuerte || A.pesado) ? "attack_heavy" : "attack_impact", 80.f);
		const SColor colImp = A.rival
			? SColor(255, 255, 88, 72)
			: (A.fuerte ? SColor(255, 255, 162, 56) : SColor(255, 255, 214, 92));

		const float H = (float)mainGame->driver->getScreenSize().Height;
		const irr::core::vector3df pMundoImp = (A.directo && A.rival)
			? (A.destino + irr::core::vector3df(0.f, -0.9f, 2.0f))
			: (A.destino + irr::core::vector3df(0.f, 0.f, 0.35f));
		const vector2df pImp = Pantalla(pMundoImp);

		// Chispas direccionales afiladas disparando a lo largo del tajo y del retroceso (sin tapar al defensor con manchas)
		const int nSparks = (A.directo || A.fuerte) ? 38 : (A.pesado ? 26 : 18);
		for(int i = 0; i < nSparks; ++i) {
			const float baseAng = (i % 3 == 0) ? (A.tajo_ang + ((i & 1) ? 0.f : irr::core::PI)) : azar(0.f, irr::core::PI * 2.f);
			const float ang = baseAng + azar(-0.28f, 0.28f);
			const float vel = azar(0.45f, (A.fuerte || A.directo) ? 1.55f : 1.05f) * (H / 640.f);
			AgregarParticula(
				pImp + vector2df(azar(-8.f, 8.f), azar(-8.f, 8.f)),
				vector2df(std::cos(ang) * vel, std::sin(ang) * vel),
				azar(280.f, 640.f),
				azar(0.012f, 0.026f) * H,
				0.0007f * (H / 640.f),
				(i % 3 == 0) ? SColor(255, 255, 252, 238) : colImp,
				true);
		}
		if(A.fuerte || A.directo) {
			for(int i = 0; i < (A.directo ? 4 : 3); ++i)
				ExplosionEn(A.destino + irr::core::vector3df(azar(-0.48f, 0.48f), azar(-0.38f, 0.38f), 0.14f), A.directo ? 0.17f : 0.14f, i * 75.f);
		}

		const float shakeStr = (A.directo || A.fuerte) ? 0.52f : (A.pesado ? 0.36f : (A.atk >= 1500 ? 0.25f : 0.16f));
		const float shakeDur = (A.directo || A.fuerte) ? 760.f : (A.pesado ? 560.f : 420.f);
		Sacudir(shakeStr, shakeDur);

		if(A.directo && A.rival)
			A.vineta_t = 0.f;

		if((!gGameConfig || gGameConfig->ultra_duel_vfx) && mainGame && mainGame->driver) {
			const auto scr = mainGame->driver->getScreenSize();
			if(scr.Width > 0 && scr.Height > 0) {
				const float swRad = A.directo ? 0.65f : (A.fuerte ? 0.54f : (A.pesado ? 0.42f : 0.32f));
				const float swDur = A.directo ? 0.85f : (A.fuerte ? 0.68f : (A.pesado ? 0.54f : 0.44f));
				const float swStr = A.directo ? 0.044f : (A.fuerte ? 0.034f : (A.pesado ? 0.025f : 0.018f));
				shaders::TriggerShockwave(pImp.X / (float)scr.Width, pImp.Y / (float)scr.Height, swRad, swDur, swStr, colImp);
			}
		}
	}
	if(A.t >= A.dur && A.vineta_t < 0.f)
		A = Ataque{};
	else if(A.t >= A.dur) {
		A.carta = nullptr;
		A.objetivo = nullptr;
		A.t = -1.f;
	}
}

void DibujarEstela() {
	if(!A.carta || A.t < 0.f)
		return;

	const float H = (float)mainGame->driver->getScreenSize().Height;
	const SColor col = A.rival
		? SColor(255, 255, 82, 68)
		: (A.fuerte ? SColor(255, 255, 148, 48) : SColor(255, 255, 206, 80));

	// 1) Aura energetica envolviendo al atacante fuerte durante el impulso y la embestida
	if((A.fuerte || A.pesado) && A.t > AT_SUBE * 0.35f && A.t < AT_HITSTOP + 80.f) {
		const float seg = TiempoSegundos();
		const vector2df p = Pantalla(A.origen + CalcularPoseAtacanteEn(A.t).off);
		const int nf = A.fuerte ? 6 : 3;
		for(int i = 0; i < nf; ++i) {
			const float f = std::fmod(seg * 6.2f + i * (1.f / (float)nf), 1.f);
			Brillo(vector2df(p.X + std::sin(i * 2.1f + seg * 15.f) * H * 0.035f, p.Y - f * H * 0.09f),
				   H * (0.11f - f * 0.055f),
				   escala(i % 2 ? col : SColor(255, 255, 230, 128), 0.56f * (1.f - f)));
		}
	}

	// 2) Cinta luminosa 3D siguiendo la trayectoria curva real de la embestida
	if(A.t > AT_SUBE * 0.85f && A.t < AT_VUELVE + 90.f) {
		const float a = (A.t < AT_HITSTOP)
			? clamp01((A.t - AT_SUBE * 0.85f) / 90.f)
			: (1.f - clamp01((A.t - AT_HITSTOP) / 200.f));
		if(a > 0.01f) {
			const float tCap = std::min(A.t, AT_CHOQUE);
			constexpr int N = 11;
			vector2df pts[N];
			for(int i = 0; i < N; ++i) {
				const float ts = std::max(AT_SUBE * 0.7f, tCap - (float)i * 16.f);
				pts[i] = Pantalla(A.origen + CalcularPoseAtacanteEn(ts).off);
			}
			for(int i = 0; i < N - 1; ++i) {
				const vector2df d = pts[i] - pts[i + 1];
				const float len = d.getLength();
				if(len < 1.f) continue;
				const vector2df n(-d.Y / len, d.X / len);
				const float f0 = 1.f - (float)i / (float)(N - 1);
				const float f1 = 1.f - (float)(i + 1) / (float)(N - 1);
				const float wBase = H * (A.fuerte ? 0.050f : (A.pesado ? 0.042f : 0.034f));
				const float w0 = wBase * f0, w1 = wBase * f1;
				const vector2df q[4] = { pts[i] + n * w0, pts[i + 1] + n * w1, pts[i] - n * w0, pts[i + 1] - n * w1 };
				const SColor c0 = escala(col, 0.58f * a * f0);
				const SColor c1 = escala(col, 0.58f * a * f1);
				const SColor cols[4] = { c0, c1, c0, c1 };
				Quad4(tBlanco, q, cols, true);
			}
			Brillo(pts[0], H * (A.fuerte ? 0.18f : 0.14f), escala(SColor(255, 255, 248, 210), 0.50f * a));
		}
	}

	// 3) Tajo diagonal gigante estilo Master Duel (y doble cruz en >=2500 ATK o ataque directo)
	if(A.tajo_t >= 0.f && A.tajo_t < 360.f) {
		const float p = clamp01(A.tajo_t / 340.f);
		const float al = (p < 0.14f) ? (p / 0.14f) : std::pow(1.f - (p - 0.14f) / 0.86f, 1.45f);
		const irr::core::vector3df pMundoImp = (A.directo && A.rival)
			? (A.destino + irr::core::vector3df(0.f, -0.9f, 2.0f))
			: (A.destino + irr::core::vector3df(0.f, 0.f, 0.35f));
		const vector2df pImp = Pantalla(pMundoImp);
		const float largo = H * (A.directo ? 0.62f : (A.fuerte ? 0.54f : (A.pesado ? 0.46f : 0.38f)));
		const float grosor = H * ((A.fuerte || A.directo) ? 0.028f : 0.022f) * (1.f - 0.52f * p);

		// Destello breve de contacto (sin tapar al defensor con una nube opaca)
		if(p < 0.32f)
			Brillo(pImp, largo * 0.65f, escala(SColor(255, 255, 252, 236), (1.f - p / 0.32f) * 0.92f));
		DibujarTajoUnaHoja(pImp, largo, grosor, A.tajo_ang, p, col, al);

		if((A.pesado || A.fuerte || A.directo) && A.tajo_t >= 32.f) {
			const float p2 = clamp01((A.tajo_t - 32.f) / 310.f);
			const float al2 = (p2 < 0.14f) ? (p2 / 0.14f) : std::pow(1.f - (p2 - 0.14f) / 0.86f, 1.45f);
			DibujarTajoUnaHoja(pImp, largo * 0.88f, grosor * 0.90f, A.tajo_ang + 1.54f, p2, col, al2 * 0.95f);
		}
	}
}
}

int StartAttack(ClientCard* atacante, ClientCard* objetivo, float xd, float yd) {
	if(gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp || !atacante)
		return 0;
	A = Ataque{};
	A.carta = atacante;
	A.objetivo = objetivo;
	A.origen = atacante->curPos;
	A.destino = objetivo ? objetivo->curPos : irr::core::vector3df(xd, yd, 0.f);
	A.directo = !objetivo;
	A.rival = (atacante->controler == 1);
	if(A.directo)
		A.destino = irr::core::vector3df(FIELD_X, A.rival ? 4.45f : -3.35f, 0.f);
	A.atk = atacante->attack;
	A.pesado = atacante->attack >= 2500;
	A.fuerte = atacante->attack >= 3000;
	A.curve_dir = (A.origen.X <= FIELD_X) ? -1.f : 1.f;
	A.tajo_ang = A.rival ? 0.56f : -0.60f;
	A.t = 0.f;
	if(_wgetenv(L"FINO_LOG"))
		if(FILE* f = _wfopen(_wgetenv(L"FINO_LOG"), L"a")) {
			fprintf(f, "inicio ataque %lld\n", (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
			fclose(f);
		}
	return (int)std::ceil((AT_VUELVE + 160.f) * 60.f / 1000.f);
}

bool AtaqueOffset(const ClientCard* pcard, float* x, float* y, float* z) {
	if(!A.carta || pcard != A.carta || A.t < 0.f)
		return false;
	const auto o = OffsetAtaque(A.t);
	*x = o.X, *y = o.Y, *z = o.Z;
	return true;
}

bool AtaqueTransform(const ClientCard* pcard, float* m16) {
	if(!pcard || !m16 || A.t < 0.f)
		return false;
	irr::core::vector3df dir, side;
	float dist = 0.f;
	if(A.carta && pcard == A.carta) {
		EjesAtaque(dir, side, dist);
		const PoseAtaque3D P = CalcularPoseAtacanteEn(A.t);
		AplicarTransformMundo3D(m16, dir, side, P.yaw, P.pitch, P.roll, P.sx, P.sy, P.off);
		return true;
	}
	if(A.objetivo && pcard == A.objetivo && (pcard->location & LOCATION_MZONE)) {
		PoseAtaque3D P{};
		if(CalcularPoseDefensor(P)) {
			EjesAtaque(dir, side, dist);
			AplicarTransformMundo3D(m16, dir, side, P.yaw, P.pitch, P.roll, P.sx, P.sy, P.off);
			return true;
		}
	}
	return false;
}

bool AtaqueFantasmaTransform(const ClientCard* pcard, int paso, float* m16, float* outAlpha) {
	if(!pcard || !m16 || !outAlpha || !A.carta || pcard != A.carta || A.t < AT_SUBE || A.t > AT_VUELVE)
		return false;
	const float fadeOut = (A.t < AT_HITSTOP)
		? clamp01((A.t - AT_SUBE) / 65.f)
		: (1.f - clamp01((A.t - AT_HITSTOP) / (AT_VUELVE - AT_HITSTOP)));
	if(fadeOut <= 0.02f)
		return false;
	const float dtBack = (float)paso * 34.f;
	const float tg = std::max(AT_SUBE * 0.75f, std::min(A.t, AT_CHOQUE) - dtBack);
	irr::core::vector3df dir, side;
	float dist = 0.f;
	EjesAtaque(dir, side, dist);
	const PoseAtaque3D P = CalcularPoseAtacanteEn(tg);
	AplicarTransformMundo3D(m16, dir, side, P.yaw, P.pitch, P.roll, P.sx, P.sy, P.off);
	const float baseAlpha = (paso == 1) ? 0.36f : ((paso == 2) ? 0.22f : 0.12f);
	*outAlpha = baseAlpha * fadeOut;
	return true;
}

vector2df Pantalla(irr::core::vector3df p) {
	auto s = mainGame->device->getSceneManager()->getSceneCollisionManager()->getScreenCoordinatesFrom3DPosition(p, mainGame->camera);
	return vector2df((float)s.X, (float)s.Y);
}

bool AnimacionActiva() {
	return E.activo || A.carta != nullptr;
}

bool AtaqueEnCurso() {
	return A.carta != nullptr && A.t >= 0;
}

void MarcarDemoGrande() {
	E.extra = true;
	E.grande = true;
}

}
}

// EDOPro Fino: invocacion animada (presentacion grande, caida con peso, impacto con particulas).
// Solo dibuja: no cambia reglas, mensajes ni nada que vaya al servidor.
#include "fino_fx.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <mutex>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
namespace {
inline std::string fino_w2u8(const wchar_t* ws) {
	if(!ws) return {};
	std::string out;
	for(; *ws; ++ws) {
		unsigned int c = (unsigned int)*ws;
		if(c < 0x80) {
			out.push_back((char)c);
		} else if(c < 0x800) {
			out.push_back((char)(0xC0 | (c >> 6)));
			out.push_back((char)(0x80 | (c & 0x3F)));
		} else if(c < 0x10000) {
			out.push_back((char)(0xE0 | (c >> 12)));
			out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (c & 0x3F)));
		} else {
			out.push_back((char)(0xF0 | (c >> 18)));
			out.push_back((char)(0x80 | ((c >> 12) & 0x3F)));
			out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (c & 0x3F)));
		}
	}
	return out;
}
inline int _waccess(const wchar_t* path, int mode) {
	if(!path) return -1;
	return access(fino_w2u8(path).c_str(), mode == 0 ? F_OK : mode);
}
inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode) {
	if(!path || !mode) return nullptr;
	return fopen(fino_w2u8(path).c_str(), fino_w2u8(mode).c_str());
}
inline const wchar_t* _wgetenv(const wchar_t* name) {
	if(!name) return nullptr;
	const char* v = std::getenv(fino_w2u8(name).c_str());
	if(!v) return nullptr;
	static thread_local std::wstring buf;
	buf.clear();
	for(const unsigned char* p = (const unsigned char*)v; *p; ++p)
		buf.push_back((wchar_t)*p);
	return buf.c_str();
}
inline int _wtoi(const wchar_t* s) {
	return s ? (int)std::wcstol(s, nullptr, 10) : 0;
}
}
#endif
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstring>
#include <irrlicht.h>
#include "config.h"
#include "common.h"
#include "game.h"
#include "game_config.h"
#include "client_card.h"
#include "data_manager.h"
#include "image_manager.h"
#include "materials.h"
#include "deck_manager.h"
#include "server_lobby.h"
#include "CGUIImageButton/CGUIImageButton.h"
#include "utils_gui.h"
#include "ResizeablePanel/ResizeablePanel.h"
#include "sound_manager.h"
#include "CGUITTFont/CGUITTFont.h"
#include "CGUICustomTabControl/CGUICustomTabControl.h"

namespace ygo {
namespace fino {
namespace {

using irr::core::vector2df;
using irr::video::SColor;

// ---------- tiempos (ms) ----------
constexpr float GRANDE_ENTRA = 280.f;    // la carta aparece grande
constexpr float GRANDE_CAIDA = 1150.f;   // empieza a bajar
constexpr float GRANDE_IMPACTO = 1520.f; // toca el campo
constexpr float GRANDE_FIN = 2250.f;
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
	bool explota = false; // aterriza con explosion (Extra Deck o 3000+)
	bool extra = false; // viene del Extra Deck: el tablero tiembla
	Summon tipo = Summon::NORMAL;
	ClientCard* carta = nullptr;
	uint32_t code = 0;
	float t = 0;
	bool impacto_hecho = false;
	float t_impacto = 0; // momento real del golpe
	bool oculta = false;
	vector2df impacto_centro;
	float impacto_tam = 0; // alto de la carta en pantalla al caer
	SColor tinte{ 255, 255, 205, 90 };
	// sacudida de camara
	float sacudida = 0, sacudida_dur = 0, sacudida_fuerza = 0;
	bool camara_guardada = false;
	irr::core::vector3df cam_pos, cam_obj, cam_arriba;
	std::vector<Particula> particulas;
	float emitir = 0;
} E;

irr::video::ITexture* tBrillo = nullptr; // punto de luz suave
irr::video::ITexture* tAnillo = nullptr; // aro de luz
irr::video::ITexture* tRayo = nullptr;   // haz vertical
irr::video::ITexture* tBlanco = nullptr;
irr::video::ITexture* tLado = nullptr;   // canto metalico del tablero
irr::video::ITexture* tCartaHD = nullptr;
uint32_t codigoHD = 0;
std::mt19937 rng{ 1234 };

float azar(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
float easeOutBack(float x) { const float c1 = 1.70158f, c3 = c1 + 1; return 1 + c3 * std::pow(x - 1, 3.f) + c1 * std::pow(x - 1, 2.f); }
float easeOutCubic(float x) { return 1 - std::pow(1 - x, 3.f); }
float easeInCubic(float x) { return x * x * x; }
float easeInOutSine(float x) { return -(std::cos(irr::core::PI * x) - 1) / 2; }
SColor escala(SColor c, float f) {
	f = clamp01(f);
	return SColor(c.getAlpha() * f, c.getRed() * f, c.getGreen() * f, c.getBlue() * f);
}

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
void Quad4(irr::video::ITexture* tex, const vector2df c[4], const SColor col[4], bool sumar, irr::core::rectf uv = { 0, 0, 1, 1 }) {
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

vector2df Centro(const vector2df c[4]) {
	return { (c[0].X + c[1].X + c[2].X + c[3].X) / 4, (c[0].Y + c[1].Y + c[2].Y + c[3].Y) / 4 };
}

void Sacudir(float fuerza, float dur) {
	E.sacudida = 0;
	E.sacudida_dur = dur;
	E.sacudida_fuerza = fuerza;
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
}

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

void DibujarFranja(vector2df centro, float ancho, float alto, float aparecer) {
	Fuentes(mainGame->driver->getScreenSize().Height);
	auto driver = mainGame->driver;
	const auto* datos = gDataManager->GetCardData(E.code);
	const float a = clamp01(aparecer);
	if(a <= 0)
		return;
	const int x0 = (int)(centro.X - ancho / 2 * easeOutCubic(a)), x1 = (int)(centro.X + ancho / 2 * easeOutCubic(a));
	const int y0 = (int)(centro.Y - alto / 2), y1 = (int)(centro.Y + alto / 2);
	Rect3((float)x0, (float)y0, (float)x1, (float)y1, SColor(0, 18, 28, 52), SColor((irr::u32)(230 * a), 18, 28, 52));
	Rect3((float)x0, (float)y0, (float)x1, y0 + 2.f, SColor(0, 255, 210, 110), SColor((irr::u32)(255 * a), 255, 210, 110));
	Rect3((float)x0, y1 - 2.f, (float)x1, (float)y1, SColor(0, 255, 210, 110), SColor((irr::u32)(255 * a), 255, 210, 110));
	if(a < 0.6f)
		return;
	const float ta = clamp01((a - 0.6f) / 0.4f);
	const auto nombre = gDataManager->GetName(E.code);
	irr::core::stringw txt(nombre.data(), (irr::u32)nombre.size());
	const irr::core::recti rNombre(x0, y0 + (int)(alto * 0.26f), x1, y0 + (int)(alto * 0.62f));
	const irr::core::recti rSombra = rNombre + irr::core::vector2di(2, 2);
	fNombre->draw(txt, rSombra, SColor((irr::u32)(200 * ta), 0, 0, 0), true, true);
	fNombre->draw(txt, rNombre, SColor((irr::u32)(255 * ta), 255, 245, 225), true, true);
	if(!datos)
		return;
	// estrellas / rango / link
	const bool link = datos->type & TYPE_LINK;
	const int nivel = link ? 0 : (int)(datos->level & 0xff);
	const float paso = alto * 0.2f;
	for(int i = 0; i < nivel && i < 13; ++i) {
		const vector2df p{ centro.X + (i - (nivel - 1) / 2.f) * paso, y0 + alto * 0.13f };
		const SColor c = (datos->type & TYPE_XYZ) ? SColor(255, 200, 200, 220) : SColor(255, 255, 196, 70);
		Brillo(p, paso * 1.9f, escala(c, ta * 0.9f));
		Brillo(p, paso * 0.8f, escala(SColor(255, 255, 255, 255), ta));
	}
	irr::core::stringw stats;
	auto num = [](int32_t v) { return v < 0 ? irr::core::stringw(L"?") : irr::core::stringw(v); };
	if(link)
		stats = irr::core::stringw(L"LINK-") + irr::core::stringw(datos->level & 0xff) + L"   ATK " + num(datos->attack);
	else if(datos->type & TYPE_MONSTER)
		stats = irr::core::stringw(L"ATK ") + num(datos->attack) + L"   DEF " + num(datos->defense);
	const irr::core::recti rStats(x0, y0 + (int)(alto * 0.68f), x1, y1 - 4);
	fStats->draw(stats, rStats + irr::core::vector2di(1, 1), SColor((irr::u32)(200 * ta), 0, 0, 0), true, true);
	fStats->draw(stats, rStats, SColor((irr::u32)(255 * ta), 170, 215, 255), true, true);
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
float t_captura_base = 0;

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

// invocaciones "grandes" (del Extra, de sacrificio o nivel 7+): llevan la animacion larga
// el sonido de explosion es solo para los del Extra Deck o con 3000 de ATK o mas
bool InvocacionExplota(uint32_t code) {
	const auto* d = gDataManager->GetCardData(code);
	if(!d || !(d->type & TYPE_MONSTER) || (d->type & TYPE_TOKEN))
		return false;
	return (d->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK)) || (int32_t)d->attack >= 3000;
}

bool InvocacionGrande(uint32_t code, bool normal) {
	const auto* datos = gDataManager->GetCardData(code);
	if(!datos || !(datos->type & TYPE_MONSTER) || (datos->type & TYPE_TOKEN))
		return false;
	const bool extra = datos->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK);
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
		const bool extra = datos->type & (TYPE_FUSION | TYPE_SYNCHRO | TYPE_XYZ | TYPE_LINK);
		const int nivel = (int)(datos->level & 0xff);
		grande = extra || nivel >= (tipo == Summon::NORMAL ? 5 : 7);
		es_extra = extra;
	}
	if(E.camara_guardada && mainGame->camera) {
		mainGame->camera->setPosition(E.cam_pos);
		mainGame->camera->setTarget(E.cam_obj);
		mainGame->camera->setUpVector(E.cam_arriba);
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
	if(datos) {
		if(datos->type & TYPE_FUSION) E.tinte = SColor(255, 205, 120, 255);
		else if(datos->type & TYPE_SYNCHRO) E.tinte = SColor(255, 235, 240, 255);
		else if(datos->type & TYPE_XYZ) E.tinte = SColor(255, 150, 170, 255);
		else if(datos->type & TYPE_LINK) E.tinte = SColor(255, 90, 180, 255);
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

void Before3D() {
	DibujarCantoTablero();
	auto cam = mainGame->camera;
	if(!cam)
		return;
	if(E.sacudida_dur > 0 && E.sacudida < E.sacudida_dur) {
		if(!E.camara_guardada) {
			E.cam_pos = cam->getPosition();
			E.cam_obj = cam->getTarget();
			E.cam_arriba = cam->getUpVector();
			E.camara_guardada = true;
		}
		E.sacudida += (float)mainGame->delta_time;
		const float s = E.sacudida / 1000.f;
		// tambaleo amortiguado: golpe fuerte al inicio que se va calmando
		const float k = E.sacudida_fuerza * std::exp(-s / 0.16f);
		const float pi2 = irr::core::PI * 2;
		const irr::core::vector3df off(std::sin(pi2 * 7.f * s) * k * 0.45f,
									   std::sin(pi2 * 5.3f * s + 1.f) * k * 0.35f,
									   -std::fabs(std::cos(pi2 * 8.5f * s)) * k);
		const irr::core::vector3df mira(std::sin(pi2 * 6.f * s + 0.5f) * k * 0.25f, 0, std::sin(pi2 * 9.f * s) * k * 0.3f);
		cam->setPosition(E.cam_pos + off);
		cam->setTarget(E.cam_obj + off * 0.4f + mira);
		cam->setUpVector(E.cam_arriba + irr::core::vector3df(std::sin(pi2 * 6.5f * s) * k * 0.12f, 0, 0));
	} else if(E.camara_guardada) {
		cam->setPosition(E.cam_pos);
		cam->setTarget(E.cam_obj);
		cam->setUpVector(E.cam_arriba);
		E.camara_guardada = false;
		E.sacudida_dur = 0;
	}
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
			// oscurecer el fondo
			float oscuro = 0;
			if(t < GRANDE_ENTRA) oscuro = t / GRANDE_ENTRA;
			else if(t < GRANDE_CAIDA) oscuro = 1;
			else oscuro = 1 - clamp01((t - GRANDE_CAIDA) / (GRANDE_IMPACTO - GRANDE_CAIDA));
			if(oscuro > 0)
				driver->draw2DRectangle(SColor((irr::u32)(170 * oscuro), 4, 6, 14), irr::core::recti(0, 0, (int)W, (int)H));
			// rayo divino marcando la zona donde va a caer
			vector2df esq[4];
			SColor ccarta(255, 255, 255, 255);
			if(t < GRANDE_CAIDA) {
				const float e = clamp01(t / GRANDE_ENTRA);
				const float s = 0.55f + 0.45f * easeOutBack(e);
				const float flota = std::sin(t / 1000.f * 2.6f) * H * 0.008f;
				const float giro = (1 - easeOutCubic(e)) * -0.14f + std::sin(t / 1000.f * 1.7f) * 0.012f;
				const float inclinar = (1 - easeOutCubic(e)) * 0.35f + std::sin(t / 1000.f * 2.1f) * 0.04f;
				const vector2df c{ centro.X, centro.Y + flota };
				// rayos girando detras
				const float rayos = clamp01(t / 400.f);
				const float diag = std::sqrt(W * W + H * H);
				for(int i = 0; i < 7; ++i) {
					const float ang = i * irr::core::PI / 7 + t / 1000.f * 0.3f;
					const float ancho_r = alto * ((i % 2) ? 0.10f : 0.16f);
					QuadRotado(tRayo, c, ancho_r, diag * 2.2f, ang, escala(E.tinte, 0.30f * rayos), true);
				}
				Brillo(c, diag * 1.1f, escala(E.tinte, 0.30f * rayos));
				Brillo(c, alto * 1.5f, escala(E.tinte, 0.55f * rayos));
				EmitirMotas(c, ancho, alto, dt);
				EsquinasRect(c, ancho * s, alto * s, giro, inclinar, esq);
				ccarta = SColor((irr::u32)(255 * clamp01(e * 1.6f)), 255, 255, 255);
				// destello al aparecer
				if(t < 380.f)
					Brillo(c, alto * 2.2f, escala(SColor(255, 255, 255, 255), 1 - t / 380.f));
			} else if(t < GRANDE_IMPACTO && hay_campo) {
				// anticipacion: se encoge y sube un poco; luego cae acelerando (peso)
				vector2df inicio[4];
				EsquinasRect(centro, ancho, alto, 0, 0, inicio);
				const float tAnt = 200.f;
				const float u = t - GRANDE_CAIDA;
				if(u < tAnt) {
					const float k = easeInOutSine(u / tAnt);
					EsquinasRect({ centro.X, centro.Y - H * 0.035f * k }, ancho * (1 - 0.12f * k), alto * (1 - 0.12f * k), 0.05f * k, 0, esq);
				} else {
					vector2df desde[4];
					EsquinasRect({ centro.X, centro.Y - H * 0.035f }, ancho * 0.88f, alto * 0.88f, 0.05f, 0, desde);
					const float k = easeInCubic(clamp01((u - tAnt) / (GRANDE_IMPACTO - GRANDE_CAIDA - tAnt)));
					for(int i = 0; i < 4; ++i)
						esq[i] = desde[i] + (campo[i] - desde[i]) * k;
					// estela
					const vector2df c = Centro(esq);
					Brillo(c, (esq[3] - esq[0]).getLength() * 1.3f, escala(E.tinte, 0.5f * k));
				}
			}
			if(t < GRANDE_IMPACTO && (t < GRANDE_CAIDA || hay_campo)) {
				Quad(cardtxt, esq, ccarta, false);
				if(t < GRANDE_CAIDA) {
					// barrido de luz sobre la carta
					const float barrido = std::fmod(t, 1500.f) / 1500.f;
					if(barrido < 0.45f) {
						const float b = barrido / 0.45f;
						const vector2df c = Centro(esq);
						QuadRotado(tRayo, { c.X - ancho * 0.7f + ancho * 1.4f * b, c.Y }, ancho * 0.35f, alto * 1.25f, 0.35f,
								   escala(SColor(255, 255, 255, 255), 0.35f * std::sin(b * irr::core::PI)), true);
					}
				}
			}
			if(t < GRANDE_CAIDA + 120.f) {
				const float ap = clamp01((t - 220.f) / 380.f) * (1 - clamp01((t - GRANDE_CAIDA) / 120.f));
				DibujarFranja({ W * 0.5f, centro.Y + alto * 0.5f + H * 0.1f }, W * 0.6f, H * 0.15f, ap);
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
	// impacto: destello + aro + rayos
	if(E.impacto_hecho && E.impacto_tam > 0) {
		const float u = E.t - E.t_impacto;
		const float A = E.impacto_tam;
		const vector2df c = E.impacto_centro;
		if(u < 700.f) {
			const float k = clamp01(u / 650.f);
			const float r = A * (0.5f + (E.grande ? 2.6f : 1.6f) * easeOutCubic(k));
			QuadRotado(tAnillo, c, r * 2, r * 1.25f, 0, escala(E.tinte, 1 - k), true);
			if(E.grande && u > 80.f) {
				const float k2 = clamp01((u - 80.f) / 600.f);
				const float r2 = A * (0.3f + 1.8f * easeOutCubic(k2));
				QuadRotado(tAnillo, c, r2 * 2, r2 * 1.25f, 0, escala(SColor(255, 255, 255, 255), 0.6f * (1 - k2)), true);
			}
		}
		if(u < 420.f) {
			const float k = clamp01(u / 420.f);
			Brillo(c, A * (E.grande ? 3.2f : 2.0f) * (0.7f + 0.3f * k), escala(SColor(255, 255, 250, 225), 1 - k));
			Brillo(c, A * 1.4f, escala(E.tinte, 1 - k));
			if(E.grande)
				for(int i = 0; i < 12; ++i) {
					const float ang = i * irr::core::PI * 2 / 12 + 0.2f;
					const vector2df dir(std::sin(ang), -std::cos(ang) * 0.62f);
					const float largo = A * (0.8f + 1.6f * easeOutCubic(k)) * ((i % 2) ? 0.7f : 1.f);
					QuadRotado(tRayo, c + dir * largo * 0.5f, A * 0.16f, largo, std::atan2(dir.Y, dir.X) + irr::core::PI / 2 + irr::core::PI,
							   escala(E.tinte, (1 - k) * 0.9f), true);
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
namespace {
float reloj = 0; // ms
irr::video::ITexture* tAura = nullptr;
irr::video::ITexture* tEstrella = nullptr;
irr::video::ITexture* tDisco = nullptr;
irr::video::ITexture* tAro = nullptr;
irr::video::ITexture* tHex = nullptr;
irr::video::ITexture* tHexAro = nullptr;
irr::gui::CGUITTFont* fLP = nullptr;      // numero grande de vida
irr::gui::CGUITTFont* fNom = nullptr;     // nombres / cabecera
irr::gui::CGUITTFont* fPan = nullptr;     // datos del panel
irr::gui::CGUITTFont* fMini = nullptr;    // textos chicos
float fuentesH = 0;

float suave(float a, float b, float x) {
	const float t = clamp01((x - a) / (b - a));
	return t * t * (3 - 2 * t);
}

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

enum class EstiloFuente {
	BLACK_ITALIC,
	BLACK,
	BOLD,
	SEMIBOLD
};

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
void RectV(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, bool sumar = false) {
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
void Icono(irr::video::ITexture* t, float cx, float cy, float tam, SColor c, bool sumar = false) {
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
const char* const NOMBRES_TIPO[25] = { "guerrero", "lanzador", "hada", "demonio", "zombi", "maquina", "aqua", "piro", "roca", "bestia_alada", "planta", "insecto",
	"trueno", "dragon", "bestia", "guerrero_bestia", "dinosaurio", "pez", "serpiente_marina", "reptil", "psiquico", "bestia_divina", "creador_divino", "wyrm", "ciberso" };

void Texto(irr::gui::CGUITTFont* f, const std::wstring& s, irr::core::recti r, SColor color, bool hcentro = false, const irr::core::recti* clip = nullptr) {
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
SColor Oscuro(SColor c, float f) {
	return SColor(c.getAlpha(), (irr::u32)(c.getRed() * f), (irr::u32)(c.getGreen() * f), (irr::u32)(c.getBlue() * f));
}

struct VidaVis { float mostrado = -1; int ultimo = -1; float golpe = 0, cura = 0, flota = -1; std::wstring flota_txt; bool flota_dano = true; };
int lpframe_antes = 0;
VidaVis vida[2];

std::unordered_map<const ClientCard*, float> arcos; // carta -> duracion total del arco (ms)
std::unordered_map<const ClientCard*, float> alturas; // carta -> altura del salto de un viaje

// emblema del jugador: circulo con aro dorado (tu) u hexagono (rival), con la inicial
void Emblema(float cx, float cy, float tam, bool rival, const std::wstring& nombre, SColor col) {
	// los dos perfiles con la misma forma: medallon redondo; dorado el tuyo, rojo el del rival
	const SColor aro = rival ? SColor(255, 215, 70, 60) : SColor(255, 225, 180, 60);
	Icono(tDisco, cx, cy, tam, SColor(255, 20, 16, 24));
	const bool cara = DibujarCara(rival ? 1 : 0, cx, cy, tam * 0.84f);
	if(!cara)
		Icono(tDisco, cx, cy, tam * 0.78f, Oscuro(col, 0.45f));
	Icono(tAro, cx, cy, tam, aro);
	for(int k = 0; k < 4; ++k) {
		const float a = irr::core::PI / 4 + k * irr::core::PI / 2;
		Icono(tDisco, cx + std::cos(a) * tam * 0.47f, cy + std::sin(a) * tam * 0.47f, tam * 0.16f, aro);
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
		const float k = 0.5f + 0.5f * std::sin(reloj / 1000.f * irr::core::PI * 4);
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
		const std::wstring txt = L"ESPERANDO";
		const int w = AnchoTexto(fMini, txt);
		const float puntos = std::fmod(esperando_t / 400.f, 4.f);
		std::wstring con = txt + std::wstring((size_t)puntos, L'.');
		const float ty = y + ch + tam * 0.12f;
		Texto(fMini, con, irr::core::recti((int)(cx - w / 2.f), (int)ty, (int)(cx + w / 2.f + 40), (int)(ty + tam * 0.4f)), SColor((irr::u32)(255 * a), 170, 215, 255));
	}
}

// numero de turno arriba al centro: hexagono con el color de quien juega
void DibujarTurno(bool turno_mio, float latido) {
	const auto& d = mainGame->dInfo;
	const irr::core::recti r = mainGame->Resize(472, 14, 552, 60);
	const float cx = (r.UpperLeftCorner.X + r.LowerRightCorner.X) / 2.f, cy = (r.UpperLeftCorner.Y + r.LowerRightCorner.Y) / 2.f;
	const float tam = (float)r.getHeight() * 1.05f;
	const SColor col = turno_mio ? SColor(255, 255, 190, 40) : SColor(255, 225, 45, 40);
	Brillo({ cx, cy }, tam * 2.2f, escala(col, 0.25f + 0.15f * latido));
	Icono(tHex, cx, cy, tam * 1.08f, SColor(255, 20, 16, 24));
	Icono(tHex, cx, cy, tam * 0.9f, Oscuro(col, 0.5f));
	Icono(tHexAro, cx, cy, tam * 1.08f, SColor(255, 205, 175, 90));
	const std::wstring t = L"TURNO";
	const std::wstring n = std::to_wstring(d.turn);
	const int wt = AnchoTexto(fMini, t), wn = AnchoTexto(fNom, n);
	Texto(fMini, t, irr::core::recti((int)(cx - wt / 2.f), (int)(cy - tam * 0.36f), (int)(cx + wt / 2.f + 2), (int)(cy - tam * 0.02f)), SColor(255, 235, 225, 190));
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
	const bool turno_mio = (d.turn % 2 && d.isFirst) || (!(d.turn % 2) && !d.isFirst);
	const float latido = 0.5f + 0.5f * std::sin(reloj / 1000.f * irr::core::PI * 1.2f);
	const auto pantalla = mainGame->driver->getScreenSize();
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
		if(intro >= 0) {
			const float k = clamp01((intro - (p == 0 ? 250.f : 1450.f)) / 900.f);
			v.mostrado = lp * easeOutCubic(k);
			v.ultimo = lp;
			v.cura = k > 0 && k < 1 ? 0.6f : 0.f;
		}
		if(v.ultimo < 0)
			v.ultimo = lp;
		// el numero baja/sube contando, como en Master Duel
		if(v.mostrado < 0)
			v.mostrado = (float)lp;
		{
			const float dif = lp - v.mostrado;
			const float paso = dif * std::min(1.f, dt / 260.f);
			v.mostrado += std::fabs(paso) < 1 ? (std::fabs(dif) < 1 ? dif : (dif > 0 ? 1.f : -1.f)) : paso;
		}
		if(lp < v.ultimo)
			v.golpe = 1;
		else if(lp > v.ultimo)
			v.cura = 1;
		v.ultimo = lp;
		v.golpe = std::max(0.f, v.golpe - dt / 650.f);
		v.cura = std::max(0.f, v.cura - dt / 900.f);

		const bool rival = p == 1;
		const SColor col = rival ? SColor(255, 225, 45, 40) : SColor(255, 255, 190, 40);
		const auto& nombres = (p == 0) == (bool)d.isTeam1 ? d.selfnames : d.opponames;
		const size_t actual = std::min<size_t>(d.current_player[p], nombres.empty() ? 0 : nombres.size() - 1);
		const std::wstring nombre = nombres.empty() ? L"" : nombres[actual];
		// placa: tu abajo a la izquierda del campo, el rival arriba a la derecha (como Master Duel)
		irr::core::recti r = rival ? mainGame->Resize(812, 4, 1020, 50) : mainGame->Resize(4, 4, 212, 50);
		const float temblor = v.golpe * v.golpe * mainGame->Resize(0, 0, 6, 0).getWidth();
		r += irr::core::vector2di((irr::s32)(std::sin(reloj * 0.12f) * temblor), (irr::s32)(std::cos(reloj * 0.19f) * temblor * 0.6f));
		const float x0 = (float)r.UpperLeftCorner.X, y0 = (float)r.UpperLeftCorner.Y;
		const float x1 = (float)r.LowerRightCorner.X, y1 = (float)r.LowerRightCorner.Y;
		const float h = y1 - y0, emb = h * 1.02f;
		// el emblema va del lado de afuera; la placa se desvanece hacia adentro
		const float ex = rival ? x1 - emb / 2 : x0 + emb / 2;
		const float px0 = rival ? x0 : x0 + emb * 0.55f, px1 = rival ? x1 - emb * 0.55f : x1;
		const float yn = y0 + h * 0.36f; // fin de la franja del nombre
		const SColor fondo(215, 8, 10, 16), nada(0, 8, 10, 16);
		if(rival) RectH(px0, y0, px1, y1, nada, fondo);
		else RectH(px0, y0, px1, y1, fondo, nada);
		// franja del nombre un poco mas clara
		if(rival) RectH(px0, y0, px1, yn, SColor(0, 30, 30, 36), SColor(200, 30, 30, 36));
		else RectH(px0, y0, px1, yn, SColor(200, 30, 30, 36), SColor(0, 30, 30, 36));
		// linea de color arriba (mas viva en tu turno)
		const bool es_turno = (p == 0) == turno_mio;
		const SColor lc = escala(col, es_turno ? 0.75f + 0.25f * latido : 0.55f);
		const float g = std::max(2.f, h * 0.05f);
		if(rival) RectH(px0, y0, px1, y0 + g, SColor(0, lc.getRed(), lc.getGreen(), lc.getBlue()), lc);
		else RectH(px0, y0, px1, y0 + g, lc, SColor(0, lc.getRed(), lc.getGreen(), lc.getBlue()));
		if(es_turno)
			RectV(px0, y0 - g * 2, px1, y0 + g * 3, SColor(0, 0, 0, 0), escala(col, 0.25f * latido), true);
		// nombre
		const float pad = h * 0.22f;
		// zona de texto: sin meterse debajo del emblema
		const float tx0 = rival ? px0 + pad : x0 + emb + pad * 0.6f;
		const float tx1 = rival ? x1 - emb - pad * 0.6f : px1 - pad;
		const int wn = AnchoTexto(fNom, nombre);
		irr::core::recti rn = rival ? irr::core::recti((int)(tx1 - wn), (int)(y0 + g), (int)tx1, (int)yn)
									: irr::core::recti((int)tx0, (int)(y0 + g), (int)tx1, (int)yn);
		Texto(fNom, nombre, rn, SColor(255, 255, 255, 255));
		// LP grande
		const std::wstring num = std::to_wstring((int)std::lround(v.mostrado));
		const int wl = AnchoTexto(fLP, num), wlp = AnchoTexto(fNom, L"LP");
		const SColor cnum = v.golpe > 0.02f ? SColor(255, 255, (irr::u32)(255 - 170 * v.golpe), (irr::u32)(255 - 200 * v.golpe))
											: (v.cura > 0.02f ? SColor(255, (irr::u32)(255 - 120 * v.cura), 255, (irr::u32)(255 - 120 * v.cura)) : SColor(255, 255, 255, 255));
		const int yl0 = (int)yn, yl1 = (int)y1;
		const int xl = rival ? (int)(tx1 - wl) : (int)(tx0 + wlp + h * 0.15f);
		Texto(fNom, L"LP", irr::core::recti(xl - wlp - (int)(h * 0.15f), yl0 + (int)(h * 0.12f), xl, yl1), SColor(255, 230, 230, 235));
		Texto(fLP, num, irr::core::recti(xl, yl0 - (int)(h * 0.04f), xl + wl + 4, yl1), cnum);
		if(v.golpe > 0)
			RectH(px0, y0, px1, y1, escala(SColor(255, 255, 30, 20), rival ? 0.f : v.golpe * 0.5f), escala(SColor(255, 255, 30, 20), rival ? v.golpe * 0.5f : 0.f));
		Emblema(ex, (y0 + y1) / 2, emb, rival, nombre, col);
		if(v.flota >= 0) {
			v.flota += dt;
			const float k = v.flota / 1400.f;
			if(k >= 1) {
				v.flota = -1;
			} else {
				const float al = k < 0.1f ? k / 0.1f : (k > 0.7f ? (1 - k) / 0.3f : 1.f);
				const float sube = easeOutCubic(std::min(1.f, k * 2.f)) * h * 0.7f;
				const int wf = AnchoTexto(fLP, v.flota_txt);
				const int fx = rival ? (int)(x1 - emb - h * 0.2f - wf) : (int)(x0 + emb + h * 0.2f);
				const int fy = (int)(y1 + h * 0.15f + sube);
				const SColor cf = v.flota_dano ? SColor((irr::u32)(255 * al), 255, 70, 50) : SColor((irr::u32)(255 * al), 80, 255, 120);
				Texto(fLP, v.flota_txt, irr::core::recti(fx, fy, fx + wf + 4, fy + (int)h), cf);
			}
		}
	}
	(void)pantalla;
	DibujarTurno(turno_mio, latido);
	return true;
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

namespace { void DibujarEstela(); void AvanzarAtaque(float dt); }
void FlechaAtaque(irr::core::vector3df desde, irr::core::vector3df hasta, float k, float alfa);
void ExplosionEn(irr::core::vector3df pos, float tam_rel, float retraso);
// antes de las cartas: aura de las cartas poderosas
// aura de los monstruos fuertes: se dibuja debajo de las cartas (desde DibujarTablero) para no teñirlas
void AurasCampo() {
	if(!mainGame->dInfo.isInDuel || mainGame->dInfo.isCatchingUp)
		return;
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
	const float seg = reloj / 1000.f;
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
namespace {
bool panel_aplicado = false;
bool vis_img = false, vis_infos = false;
// tamanos originales del panel de EDOPro (se devuelven al salir del duelo)
irr::core::recti rect_infos, rect_log, rect_chat, rect_sistema;
irr::video::ITexture* tEspada = nullptr;
irr::video::ITexture* tEscudo = nullptr;
irr::gui::CGUITTFont* fTexto = nullptr;
float fuentesPanelH = 0;

struct PanelEstado {
	uint32_t code = 0;
	float aparecer = 0;      // 0..1 animacion de entrada
	float scroll = 0, scroll_obj = 0;
	int ancho_wrap = 0;
	std::vector<std::wstring> lineas;
	irr::core::recti caja;   // ultima caja dibujada (para la rueda)
	irr::core::recti scroll_track;
	float scroll_view_h = 0.f;
	float line_h = 16.f;
	float max_scroll = 0;
	bool dragging_scroll = false;
};
PanelEstado P;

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

// fondo del panel: azul marino con borde fino y esquinas claras
void IconoAtlas(int celda, float cx, float cy, float tam, SColor c);
int CeldaRaza(uint64_t raza);

void FondoPanel(float x0, float y0, float x1, float y1, float a) {
	RectV(x0, y0, x1, y1, SColor((irr::u32)(240 * a), 32, 32, 35), SColor((irr::u32)(240 * a), 12, 12, 14));
	Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(150 * a), 200, 160, 60));
	const float e = (x1 - x0) * 0.06f, g = 2;
	const SColor c((irr::u32)(230 * a), 205, 210, 220);
	Linea(x0, y1 - g, x0 + e, y1 - g, g, c);
	Linea(x0, y1 - e, x0, y1 - g, g, c);
	Linea(x1 - e - g, y1 - g, x1 - g, y1 - g, g, c);
	Linea(x1 - g, y1 - e, x1 - g, y1 - g, g, c);
}
}

// menu de inicio: se dibuja encima de la ventana de EDOPro (los clics siguen yendo a sus botones)
void DibujarMenuInicio() {
	auto g = mainGame;
	auto win = g->wMainMenu;
	if(!win || !win->isTrulyVisible())
		return;
	for(const auto& f : g->fadingList)
		if(f.guiFading == win)
			return;
	FuentesHUD();
	static std::unordered_map<irr::gui::IGUIElement*, float> brillo;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const auto R = win->getAbsolutePosition();
	const float s = (float)g->driver->getScreenSize().Height / 640.f;
	const float x0 = (float)R.UpperLeftCorner.X - 14 * s, y0 = (float)R.UpperLeftCorner.Y - 30 * s;
	const float x1 = (float)R.LowerRightCorner.X + 14 * s, y1 = (float)R.LowerRightCorner.Y + 12 * s;
	// fondo: vidrio oscuro con borde dorado y titulo
	Brillo({ (x0 + x1) / 2, (y0 + y1) / 2 }, (x1 - x0) * 1.3f, SColor(255, 30, 70, 150));
	RectV(x0, y0, x1, y1, SColor(245, 16, 24, 40), SColor(245, 6, 8, 14));
	RectV(x0, y0, x1, y0 + (y1 - y0) * 0.25f, escala(SColor(255, 140, 190, 255), 0.12f), SColor(255, 0, 0, 0), true);
	Contorno(x0, y0, x1 - 1, y1 - 1, 2, SColor(255, 200, 160, 70));
	Contorno(x0 + 4 * s, y0 + 4 * s, x1 - 1 - 4 * s, y1 - 1 - 4 * s, 1, SColor(110, 200, 160, 70));
	if(fNom) {
		const irr::core::recti rt((int)x0, (int)(y0 + 8 * s), (int)x1, (int)(y0 + 34 * s));
		Texto(fNom, L"EDOPRO  FINO", rt, SColor(255, 255, 220, 130), true);
	}
	const float lx = (x0 + x1) / 2, ly = y0 + 40 * s;
	Linea(lx - (x1 - x0) * 0.32f, ly, lx + (x1 - x0) * 0.32f, ly, 1, SColor(160, 200, 160, 70));
	const auto m = g->device->getCursorControl()->getPosition();
	auto Mezcla = [](SColor a, SColor b, float k) { return a.getInterpolated(b, 1.f - k); };
	for(auto* hijo : win->getChildren()) {
		if(hijo->getType() != irr::gui::EGUIET_BUTTON || !hijo->isVisible() || hijo == win->getCloseButton())
			continue;
		const auto r = hijo->getAbsolutePosition();
		const bool encima = r.isPointInside(m) && hijo->isEnabled();
		float& b = brillo[hijo];
		b += ((encima ? 1.f : 0.f) - b) * (1.f - std::exp(-dt / 70.f));
		const bool hundido = encima && static_cast<irr::gui::IGUIButton*>(hijo)->isPressed();
		const float bx0 = (float)r.UpperLeftCorner.X, by0 = (float)r.UpperLeftCorner.Y + (hundido ? 1.5f * s : 0);
		const float bx1 = (float)r.LowerRightCorner.X, by1 = (float)r.LowerRightCorner.Y + (hundido ? 1.5f * s : 0);
		// tapa el boton de EDOPro con el fondo
		RectV(bx0 - 2, by0 - 2, bx1 + 2, by1 + 2, SColor(255, 11, 15, 25), SColor(255, 9, 12, 20));
		if(b > 0.01f)
			Brillo({ (bx0 + bx1) / 2, (by0 + by1) / 2 }, (bx1 - bx0) * 0.9f, escala(SColor(255, 255, 190, 70), 0.35f * b));
		// cuerpo: azul profundo que se vuelve dorado al pasar el raton
		const SColor arriba = Mezcla(SColor(255, 30, 52, 88), SColor(255, 92, 70, 28), b), abajo = Mezcla(SColor(255, 12, 20, 38), SColor(255, 46, 32, 10), b);
		RectV(bx0, by0, bx1, by1, hundido ? abajo : arriba, hundido ? arriba : abajo);
		RectV(bx0, by0, bx1, by0 + (by1 - by0) * 0.45f, escala(SColor(255, 255, 255, 255), 0.08f + 0.06f * b), SColor(255, 0, 0, 0), true);
		Contorno(bx0, by0, bx1 - 1, by1 - 1, 1, Mezcla(SColor(255, 90, 110, 150), SColor(255, 255, 210, 110), b));
		// acento a la izquierda que crece
		const float ah = (by1 - by0) * (0.35f + 0.45f * b);
		RectV(bx0 + 4 * s, (by0 + by1) / 2 - ah / 2, bx0 + 7 * s, (by0 + by1) / 2 + ah / 2, SColor(255, 255, 215, 110), SColor(255, 220, 150, 40));
		if(fNom) {
			const irr::core::recti rt((int)(bx0 + 8 * s * b), (int)by0, (int)bx1, (int)by1);
			const SColor ct = hijo->isEnabled() ? Mezcla(SColor(255, 225, 232, 245), SColor(255, 255, 230, 150), b) : SColor(255, 110, 115, 125);
			Texto(fNom, hijo->getText(), rt, ct, true, &rt);
		}
	}
}

// true si el punto cae sobre el panel de la carta (a la izquierda): ahi los clics no son del tablero
bool SobrePanelCarta(int x, int y) {
	return panel_aplicado && P.code && P.caja.isPointInside({ x, y });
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
		P.ancho_wrap = -1;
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
	// ---- texto del efecto (con saltos de linea y rueda del raton)
	const irr::core::recti rt((int)(X0 + W * 0.05f), (int)(by1 + W * 0.035f), (int)(X1 - W * 0.07f), (int)(Y1 - W * 0.09f));
	if(P.ancho_wrap != rt.getWidth()) {
		P.ancho_wrap = rt.getWidth();
		const auto txt = gDataManager->GetText(code);
		P.lineas = Envolver(fTexto, std::wstring(txt.data(), txt.size()), rt.getWidth());
	}
	const int lh = (int)(fTexto->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.08f);
	P.line_h = (float)std::max(lh, 10);
	P.scroll_view_h = (float)rt.getHeight();
	const float total = (float)(lh * P.lineas.size());
	P.max_scroll = std::max(0.f, total - rt.getHeight());
	P.scroll_obj = std::min(P.scroll_obj, P.max_scroll);
	int y = rt.UpperLeftCorner.Y - (int)P.scroll;
	for(const auto& l : P.lineas) {
		if(y + lh >= rt.UpperLeftCorner.Y && y <= rt.LowerRightCorner.Y) {
			const irr::core::recti rl(rt.UpperLeftCorner.X, y, rt.LowerRightCorner.X, y + lh);
			fTexto->drawustring(irr::core::ustring(l.c_str()), rl, alfa(SColor(255, 240, 242, 248)), false, true, &rt);
		}
		y += lh;
	}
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

// despues de la interfaz: solo avanza el reloj del HUD
namespace { void DibujarCartel(float dt); void DibujarManos(float dt); }
void DrawHUD() {
	if(!mainGame->dInfo.isInDuel)
		FinDuelo();
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	reloj += dt;
	AvanzarAtaque(dt);
	DibujarAnim2D();
	DibujarDestellos();
	DibujarPeligros();
	// DibujarMenuInicio(); // desactivado: hay que rediseñarlo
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
}

// ---------------------------------------------------------------------------
// Ataque: la carta se levanta, toma impulso, embiste y regresa
// ---------------------------------------------------------------------------
namespace {
struct Ataque {
	ClientCard* carta = nullptr;
	irr::core::vector3df origen, destino;
	float t = -1, dur = 980;
	bool directo = false, golpe = false;
	float pre = 0; // flecha antes de arrancar
	bool fuerte = false; // 3000 o mas de ATK: fuego y explosiones
};
constexpr float AT_FLECHA = 460;
Ataque A;
constexpr float AT_SUBE = 280, AT_CHOQUE = 450, AT_VUELVE = 560;

// desplazamiento de la carta atacante en el instante t
irr::core::vector3df OffsetAtaque(float t) {
	irr::core::vector3df d = A.destino - A.origen;
	d.Z = 0;
	const float dist = d.getLength();
	if(dist < 0.01f)
		return { 0, 0, 0 };
	const irr::core::vector3df dir = d / dist;
	const float llegar = A.directo ? dist - 0.3f : std::max(0.f, dist - 0.75f);
	const irr::core::vector3df atras = dir * -0.35f, golpe = dir * llegar;
	if(t < AT_SUBE) {
		const float k = easeOutCubic(t / AT_SUBE);
		return atras * k + irr::core::vector3df(0, 0, 0.9f * k);
	}
	if(t < AT_CHOQUE) {
		const float k = std::pow((t - AT_SUBE) / (AT_CHOQUE - AT_SUBE), 3.f);
		const float kl = (t - AT_SUBE) / (AT_CHOQUE - AT_SUBE);
		return atras + (golpe - atras) * k + irr::core::vector3df(0, 0, 0.9f - 0.55f * k + 0.8f * std::sin(irr::core::PI * kl));
	}
	if(t < AT_VUELVE) {
		const float k = std::sin(irr::core::PI * (t - AT_CHOQUE) / (AT_VUELVE - AT_CHOQUE));
		return golpe - dir * (0.18f * k) + irr::core::vector3df(0, 0, 0.35f);
	}
	const float k = clamp01((t - AT_VUELVE) / (A.dur - AT_VUELVE));
	const float e = k < 0.5f ? 4 * k * k * k : 1 - std::pow(-2 * k + 2, 3.f) / 2;
	return golpe * (1 - e) + irr::core::vector3df(0, 0, 0.35f * (1 - e));
}

vector2df Pantalla(irr::core::vector3df p) {
	auto s = mainGame->device->getSceneManager()->getSceneCollisionManager()->getScreenCoordinatesFrom3DPosition(p, mainGame->camera);
	return vector2df((float)s.X, (float)s.Y);
}

void AvanzarAtaque(float dt) {
	if(!A.carta || A.t < 0)
		return;
	if(A.pre > 0) {
		A.pre -= dt;
		return;
	}
	A.t += dt;
	if(!A.golpe && A.t >= AT_CHOQUE) {
		if(A.fuerte || A.directo) {
			const int n = A.directo ? 7 : 5;
			for(int i = 0; i < n; ++i)
				ExplosionEn(A.destino + irr::core::vector3df(azar(-0.55f, 0.55f), azar(-0.45f, 0.45f), 0.1f), A.directo ? 0.2f : 0.16f, i * 85.f);
		}
		A.golpe = true;
		const float H = (float)mainGame->driver->getScreenSize().Height;
		if(!E.activo) {
			E.grande = false;
			E.extra = false;
			E.tinte = SColor(255, 255, 165, 70);
		}
		Impacto(Pantalla(A.destino + irr::core::vector3df(0, 0, 0.1f)), H * (A.directo ? 0.24f : 0.17f));
		Sacudir((A.directo || A.fuerte) ? 0.4f : 0.22f, (A.directo || A.fuerte) ? 750.f : 450.f);
	}
	if(A.t >= A.dur)
		A = Ataque{};
}

void DibujarEstela() {
	if(A.carta && A.t >= 0) {
		// flecha amarilla que apunta al objetivo (o a la mano rival en ataque directo)
		const float tf = AT_FLECHA - A.pre + A.t;
		if(tf < AT_FLECHA + 280) {
			const float al = tf < AT_FLECHA ? 1.f : 1 - clamp01((tf - AT_FLECHA) / 280.f);
			FlechaAtaque(A.origen + irr::core::vector3df(0, 0, 0.05f), A.destino + irr::core::vector3df(0, 0, 0.05f), clamp01(tf / 320.f), al);
		}
	}
	if(A.carta && A.fuerte && A.t > AT_SUBE * 0.5f && A.t < AT_CHOQUE + 60) {
		// el monstruo fuerte embiste envuelto en fuego
		const float H = (float)mainGame->driver->getScreenSize().Height;
		const vector2df p = Pantalla(A.origen + OffsetAtaque(A.t));
		for(int i = 0; i < 5; ++i) {
			const float f = std::fmod(reloj / 160.f + i * 0.2f, 1.f);
			Brillo(vector2df(p.X + std::sin(i * 2.1f + reloj / 70.f) * H * 0.03f, p.Y - f * H * 0.08f), H * (0.1f - f * 0.05f),
				   escala(i % 2 ? SColor(255, 255, 110, 20) : SColor(255, 255, 190, 60), 0.6f * (1 - f)));
		}
	}
	if(!A.carta || A.t < AT_SUBE * 0.6f || A.t > AT_VUELVE + 120)
		return;
	const float a = A.t < AT_CHOQUE ? clamp01((A.t - AT_SUBE * 0.6f) / 150.f) : 1 - clamp01((A.t - AT_CHOQUE) / 230.f);
	const float H = (float)mainGame->driver->getScreenSize().Height;
	const SColor col(255, 255, 170, 70);
	for(int i = 0; i < 8; ++i) {
		const float tt = std::max(0.f, std::min(A.t, AT_CHOQUE) - i * 22.f);
		const vector2df p = Pantalla(A.origen + OffsetAtaque(tt));
		Brillo(p, H * (0.16f - i * 0.012f), escala(col, a * (0.45f - i * 0.045f)));
	}
}
}

int StartAttack(ClientCard* atacante, ClientCard* objetivo, float xd, float yd) {
	if(gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp || !atacante)
		return 0;
	A = Ataque{};
	A.carta = atacante;
	A.origen = atacante->curPos;
	A.destino = objetivo ? objetivo->curPos : irr::core::vector3df(xd, yd, 0);
	A.directo = !objetivo;
	if(A.directo) // apunta a la mano del rival
		A.destino = irr::core::vector3df(FIELD_X, atacante->controler == 0 ? -3.4f : 4.62f, 0);
	A.fuerte = atacante->attack >= 3000;
	A.pre = AT_FLECHA;
	A.t = 0;
	if(_wgetenv(L"FINO_LOG"))
		if(FILE* f = _wfopen(_wgetenv(L"FINO_LOG"), L"a")) {
			fprintf(f, "inicio ataque %lld\n", (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
			fclose(f);
		}
	return (int)std::ceil((A.dur + A.pre) * 60.f / 1000.f);
}

bool AtaqueOffset(const ClientCard* pcard, float* x, float* y, float* z) {
	if(!A.carta || pcard != A.carta || A.t < 0)
		return false;
	const auto o = OffsetAtaque(A.t);
	*x = o.X, *y = o.Y, *z = o.Z;
	return true;
}

#include "fino_anim.inc"
#include "fino_anim2.inc"
#include "fino_menus.inc"
#include "fino_carta3d.inc"
#include "fino_inspeccion.inc"
#include "fino_selector.inc"
#include "fino_efectos.inc"
#include "fino_peligros.inc"
#include "fino_principios.inc"
#include "fino_mensajes.inc"
#include "fino_deck.inc"
#include "fino_servers.inc"

}
}

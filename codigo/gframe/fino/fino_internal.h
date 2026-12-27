#ifndef FINO_INTERNAL_H
#define FINO_INTERNAL_H

// Cabecera interna compartida entre los modulos .cpp de la capa visual Fino/Ultra
// (fino_fx.cpp y fino/ui/fino_*.cpp). No incluir desde archivos externos de EDOPro.

#include "fino_fx.h"
#include "shaders/fino_shaders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <io.h>
#else
#include <cwchar>
#include <unistd.h>
namespace ygo {
namespace fino {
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
} // namespace fino
} // namespace ygo
#endif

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

using irr::core::vector2df;
using irr::video::SColor;

enum class EstiloFuente {
	BLACK_ITALIC,
	BLACK,
	BOLD,
	SEMIBOLD
};

// Reloj monotono de alta precision en segundos desde el inicio de la app
// (evita la cuantizacion IEEE-754 de ~256ms al castear timestamps u32 a float).
inline float TiempoSegundos() {
	static const auto inicio = std::chrono::steady_clock::now();
	return std::chrono::duration<float>(std::chrono::steady_clock::now() - inicio).count();
}

// Matematicas y easing compartidos
inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
inline float easeOutBack(float x) { const float c1 = 1.70158f, c3 = c1 + 1.f; return 1.f + c3 * std::pow(x - 1.f, 3.f) + c1 * std::pow(x - 1.f, 2.f); }
inline float easeOutCubic(float x) { return 1.f - std::pow(1.f - x, 3.f); }
inline float easeInCubic(float x) { return x * x * x; }
inline float easeInOutSine(float x) { return -(std::cos(irr::core::PI * x) - 1.f) / 2.f; }
inline float suave(float a, float b, float x) {
	const float t = clamp01((x - a) / (b - a));
	return t * t * (3.f - 2.f * t);
}
inline SColor escala(SColor c, float f) {
	f = clamp01(f);
	return SColor((irr::u32)(c.getAlpha() * f), (irr::u32)(c.getRed() * f), (irr::u32)(c.getGreen() * f), (irr::u32)(c.getBlue() * f));
}
inline SColor Oscuro(SColor c, float f) {
	return SColor(c.getAlpha(), (irr::u32)(c.getRed() * f), (irr::u32)(c.getGreen() * f), (irr::u32)(c.getBlue() * f));
}
inline vector2df Centro(const vector2df c[4]) {
	return { (c[0].X + c[1].X + c[2].X + c[3].X) / 4.f, (c[0].Y + c[1].Y + c[2].Y + c[3].Y) / 4.f };
}

// Tiempos de animacion de invocacion grande (ms)
constexpr float GRANDE_ENTRA = 280.f;
constexpr float GRANDE_CAIDA = 1150.f;
constexpr float GRANDE_IMPACTO = 1520.f;
constexpr float GRANDE_FIN = 2250.f;

// Recursos compartidos de HUD/Panel (definidos en fino_fx.cpp)
extern float reloj;
extern bool alfa_textura;
extern irr::video::ITexture* tBrillo;
extern irr::video::ITexture* tAnillo;
extern irr::video::ITexture* tRayo;
extern irr::video::ITexture* tBlanco;
extern irr::video::ITexture* tDisco;
extern irr::video::ITexture* tAura;
extern irr::video::ITexture* tAro;
extern irr::video::ITexture* tHex;
extern irr::video::ITexture* tHexAro;
extern irr::video::ITexture* tEstrella;
extern irr::video::ITexture* tEspada;
extern irr::video::ITexture* tEscudo;
extern irr::gui::CGUITTFont* fLP;
extern irr::gui::CGUITTFont* fNom;
extern irr::gui::CGUITTFont* fPan;
extern irr::gui::CGUITTFont* fMini;
extern irr::gui::CGUITTFont* fTexto;

// Localizacion bilingue (EN / ES con fallback en Ingles)
bool EsEspanol();
inline const wchar_t* Tr(const wchar_t* en, const wchar_t* es) { return EsEspanol() ? es : en; }

// Inicializacion de texturas y fuentes
void IniciarTexturas();
void TexturasHUD();
void TexturasPanel();
float azar(float a, float b);
irr::video::ITexture* CrearTextura(irr::video::IVideoDriver* driver, const char* nombre, int w, int h, float (*f)(float, float));
vector2df Pantalla(irr::core::vector3df p);
const wchar_t* BuscarFuenteSistema(EstiloFuente estilo);
irr::gui::CGUITTFont* Fuente(const wchar_t* preferida, float tam);
void FuentesHUD();
void FuentesPanel();

// Primitivas graficas 2D / UI Glassmorphism
void Quad4(irr::video::ITexture* tex, const vector2df c[4], const SColor col[4], bool sumar, irr::core::rectf uv = { 0, 0, 1, 1 });
void Quad(irr::video::ITexture* tex, const vector2df c[4], SColor color, bool sumar);
void QuadRotado(irr::video::ITexture* tex, vector2df centro, float w, float h, float ang, SColor color, bool sumar);
inline void AroPlano(irr::video::ITexture* t, vector2df c, float r, SColor col, float giro = 0.f) {
	QuadRotado(t, c, r * 2.f, r * 1.25f, giro, col, true);
}
void Brillo(vector2df centro, float tam, SColor color);
void RectV(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, bool sumar = false);
void RectH(float x0, float y0, float x1, float y1, SColor izq, SColor der);
void Linea(float x0, float y0, float x1, float y1, float g, SColor c);
void Contorno(float x0, float y0, float x1, float y1, float g, SColor c);
void Icono(irr::video::ITexture* t, float cx, float cy, float tam, SColor c, bool sumar = false);
void IconoAtlas(int celda, float cx, float cy, float tam, SColor c);
int CeldaRaza(uint64_t raza);
irr::video::ITexture* TexFino(const std::string& rel);
void MedallaInfo(irr::video::ITexture* t, float cx, float cy, float tam, float a);
const char* NombreAtributo(uint32_t tipo, uint32_t attr);

void Texto(irr::gui::CGUITTFont* f, const std::wstring& s, irr::core::recti r, SColor color, bool hcentro = false, const irr::core::recti* clip = nullptr);
int AnchoTexto(irr::gui::CGUITTFont* f, const std::wstring& s);
std::vector<std::wstring> Envolver(irr::gui::CGUITTFont* f, const std::wstring& texto, int ancho);

SColor ColorMarco(uint32_t type);
SColor ColorCarta(uint32_t type);
SColor ColorAura(uint32_t type);
SColor ColorAtributo(uint32_t at);

bool PanelVidrio(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, SColor borde, float radioBase, float a = 1.f, float brillo = 0.85f);
bool PillSDF(float x0, float y0, float x1, float y1, SColor arriba, SColor abajo, SColor borde, float radioPx, float bordePx = 1.f, float brillo = 0.45f, float a = 1.f);
void FondoPanel(float x0, float y0, float x1, float y1, float a);
void PintarPillRect(const irr::core::recti& rect, const std::wstring& label, SColor accent, bool primary, bool active, bool hover);

// Utilidades de cartas / widgets compartidas con modulos UI
bool EsquinasCampo(const ClientCard* pcard, vector2df out[4]);
void CartaPanel3D(int id, irr::video::ITexture* tex, float x0, float y0, float w, float h, uint32_t code, float alfa, bool vaiven, float lift, bool sombra);
void AbrirInspeccion(uint32_t code);
float DockIzquierda();
void OcultarOriginal(irr::gui::IGUIElement* el);
void RestaurarOriginal(irr::gui::IGUIElement* el);

// Menus de acciones de carta en duelo (definidos en ui/fino_menus.cpp)
void DibujarMenus();
bool ClicMenus(const irr::SEvent& ev);
bool TeclaMenus(const irr::SEvent& ev);

// Paneles de duelo Glassmorphism (ui/fino_chat.cpp, ui/fino_duel_log.cpp, ui/fino_quick_settings.cpp)
bool HayModalSobrePanelDuelo();

bool ChatVisible();
void AlternarChatVisible();
bool ChatCapturandoTeclado();
void ReiniciarChatDuelo();
void DibujarChatDuelo(float dt);
bool EventoChatDuelo(const irr::SEvent& ev);
bool SobreChatDuelo(int x, int y);

bool LogAbierto();
void AlternarLogAbierto();
void CerrarLogDuelo();
void ReiniciarLogDuelo();
void DibujarLogDuelo(float dt);
bool EventoLogDuelo(const irr::SEvent& ev);
bool SobreLogDuelo(int x, int y);

bool AjustesAbierto();
void AlternarAjustesAbierto();
void CerrarAjustesDuelo();
void ReiniciarAjustesDuelo();
void DibujarAjustesDuelo(float dt);
bool EventoAjustesDuelo(const irr::SEvent& ev);
bool SobreAjustesDuelo(int x, int y);

bool SobrePanelesDuelo(int x, int y);

// Nucleo de efectos y estado compartido de duelo (fino_fx.cpp)
extern bool lp_en_duelo;
inline bool AnimOff() { return gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp; }
inline int AFrames(float ms) { return (int)std::ceil(ms * 60.f / 1000.f); }
void AurasCampo();
void Sacudir(float fuerza, float dur);
void Impacto(vector2df centro, float alto);
void AgregarParticula(vector2df pos, vector2df vel, float vida, float tam, float gravedad, SColor color, bool raya);
bool AnimacionActiva();
bool AtaqueEnCurso();
void MarcarDemoGrande();
bool InvocacionExplota(uint32_t code);
void RegistrarArco(const ClientCard* c, float ms, float alto);
void LimpiarArco(const ClientCard* c);
bool PanelMouseEvento(const irr::SEvent& ev);

// Cartas 3D / Foil en GPU (duel/fino_carta3d.cpp)
struct Holo {
	float tx = 0, ty = 0, vtx = 0, vty = 0;           // inclinacion (radianes) y su velocidad
	float lx = 0.36f, ly = 0.26f, vlx = 0, vly = 0;   // luz sobre la carta (0..1)
	float lift = 1, vlift = 0;                        // escala al pasar el raton
	float reloj = 0;                                  // para el vaiven cuando nadie la toca
};
extern float giro_carta;
extern float recorte_x0, recorte_x1;
void AvanzarHolo(Holo& H, bool dentro, float px, float py, bool vaiven, float lift_max, float dt_ms, float giro = 1.f);
irr::video::ITexture* ObtenerFoil(int tipo_foil);
void DibujarCarta3D(irr::video::ITexture* tex, const Holo& H, float cx, float cy, float w, float h, bool holo, float alfa, bool sombra = true, int tipo_foil = 0);

// Inspeccion 3D y campo (duel/fino_inspeccion.cpp)
bool CartaEspecial(uint32_t code);
bool InspeccionActiva();
void DibujarInspeccion();
bool ClicInspeccion(const irr::SEvent& ev);

// Selectores 3D deslizables y posicion (ui/fino_selector.cpp)
extern uint32_t codigo_posicion;
void DibujarSelectores();
void DibujarInfo3D();
void DibujarPosicion3D();
bool ClicBarraLista(const irr::SEvent& ev);
bool TeclaBarraLista(const irr::SEvent& ev);

// Areas de activacion, destellos y fondos de duelo (duel/fino_efectos.cpp)
void RayoDivino(const vector2df campo[4], float t);
void DibujarAreas();
void DibujarDestellos();
void Destellos(ClientCard* pcard);
void CambiarFondo();

// Insignias de peligro y lupa de mazo (duel/fino_peligros.cpp)
void DibujarPeligros();
bool ClicPeligros(const irr::SEvent& ev);

// Sombras de vuelo, foco y principios fisicos (duel/fino_principios.cpp)
void DibujarPrincipiosCampo();
void ReiniciarPrincipios();

// Cartel de instrucciones y piedra-papel-tijera (duel/fino_mensajes.cpp)
void DibujarCartel(float dt);
void DibujarManos(float dt);
bool ClicManos(const irr::SEvent& ev);

// Animaciones de duelo, dock derecho y musica (duel/fino_anim.cpp)
enum { V_CEMENTERIO, V_DESTIERRO, V_MANO, V_MAZO, V_ROBO, V_VOLTEO, V_GIRO, V_COLOCAR, V_CONTROL, V_MATERIAL, V_CAMPO };
enum { FX_REMOLINO, FX_DESTELLO, FX_ARO };
irr::video::ITexture* TexMedalla(const std::string& nombre);
bool MedallaAtlas(int celda, float cx, float cy, float d, float hover, bool presionado, float alfa = 1.f, bool apagada = false);
void AplicarVolumen(int v);
void Registrar(ClientCard* pcard, int tipo, int frames, float alto);
void Efecto(int tipo, irr::core::vector3df pos, float dur, SColor col);
bool EstaRota(const ClientCard* c);
void DibujarAnimCampo();
void DibujarAnim2D();
bool PestanaAbierta(bool duelo);
bool MusicaAbierta();
void AbrirMusica(bool abrir);
bool PestanaLegacyAbierta();
void DetenerMusicaDuelo();
void DemoResolverCadena(uint32_t c0, uint32_t c1, ClientCard* cargaCard);

// Extras de duelo: roturas, quemado, fases 3D, moneda/dado y sonidos (duel/fino_anim2.cpp)
void Quemar(ClientCard* pcard, bool cara, irr::core::vector3df desde, irr::core::vector3df hasta, bool destierro = false);
float QuemaTotal();
bool EnFaseBatalla();
void DibujarExtrasCampo(float dt);
void DibujarExtras2D(float dt);
bool ClicFases(const irr::SEvent& ev);
void DibujarMarcasCartas();
void FlechaAtaque(irr::core::vector3df desde, irr::core::vector3df hasta, float k, float alfa);
void ExplosionEn(irr::core::vector3df pos, float tam_rel, float retraso);
bool Sonido(const char* nombre);
bool SonidoInvocar(uint32_t code, const char* tipo, bool normal);
void FinDuelo();

// Resaltador de palabras clave en descripciones de cartas + tooltip Glassmorphism (ui/fino_card_text.cpp)
struct RichCardSpan {
	std::wstring text;
	int kwId = -1;       // -1 = texto normal, >= 0 = indice en glosario de palabras clave
	int matchGroup = -1; // agrupa trozos de una misma frase envuelta en varias lineas
	int xOff = 0;        // desplazamiento horizontal en px desde el borde izquierdo de la linea
	int width = 0;       // ancho medido en px
};

struct RichCardLine {
	std::vector<RichCardSpan> spans;
};

struct RichCardTextCache {
	uint32_t code = 0;
	int wrapWidth = -1;
	int fontHeight = -1;
	bool highlighted = true;
	size_t textHash = 0;
	std::vector<RichCardLine> lines;

	void Invalidate() {
		wrapWidth = -1;
		fontHeight = -1;
		textHash = 0;
		lines.clear();
	}
};

void BeginCardTextTooltipFrame();
void PrepareRichCardText(
	RichCardTextCache& cache,
	irr::gui::CGUITTFont* font,
	uint32_t code,
	const std::wstring& text,
	int wrapWidth,
	float lineHeightScale,
	float& outTotalHeight,
	float& outLineHeight);
void DrawRichCardText(
	const RichCardTextCache& cache,
	irr::gui::CGUITTFont* font,
	const irr::core::recti& viewRect,
	const irr::core::recti& panelRect,
	float scrollY,
	float alpha,
	SColor baseColor,
	float lineHeight,
	bool allowHover);
void DrawCardTextTooltip();

} // namespace fino
} // namespace ygo

#endif // FINO_INTERNAL_H

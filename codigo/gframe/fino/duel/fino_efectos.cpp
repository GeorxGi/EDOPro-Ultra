#include "../fino_internal.h"
#include "utils.h"

namespace ygo {
namespace fino {

// EDOPro Fino: efectos escogidos en el Reproductor (se incluye dentro de namespace fino en fino_fx.cpp)
//  - areas magicas (imitacion de Magic Area VFX) al activar magias, trampas y efectos de monstruo
//  - destellos (REEBOO Pickup Sparkle) para resaltar subidas de ATK/DEF
//  - rayo divino (Ember Divine Ray) en la zona donde va a caer un monstruo fuerte
//  - fondos del duelo al azar (SBS Seamless Space Backgrounds + el de siempre)

namespace {

// ---------- areas magicas ----------
// hojas de 6x4 cuadros de 256 px a 15 cuadros por segundo (herramientas/hacer_areas.py)
constexpr int AREA_COLS = 6, AREA_FILAS = 4;
constexpr float AREA_FPS = 15.f, AREA_DUR = 1600.f; // ms
const char* const AREAS_MAGIA[] = { "cura", "onda", "hielo", "circulo_azul" };
const char* const AREAS_TRAMPA[] = { "oscura", "veneno", "rayo" };
const char* const AREAS_MONSTRUO[] = { "fuego", "sagrada", "circulo" };

struct Area {
	ClientCard* carta;
	const char* nombre;
	float t0;
};
std::vector<Area> areas;
std::mutex areas_mtx;
std::unordered_map<std::string, irr::video::ITexture*> texAreas;

irr::video::ITexture* TexArea(const char* nombre) {
	auto it = texAreas.find(nombre);
	if(it != texAreas.end())
		return it->second;
	auto t = mainGame->driver->getTexture(epro::format("./textures/fino/areas/{}.png", nombre).data());
	texAreas.emplace(nombre, t);
	return t;
}

template<size_t N>
const char* AlAzar(const char* const (&lista)[N]) {
	return lista[std::min<size_t>(N - 1, (size_t)azar(0, (float)N))];
}

} // namespace

void DibujarAreas() {
	std::lock_guard<std::mutex> lk(areas_mtx);
	for(size_t i = 0; i < areas.size();) {
		const Area& a = areas[i];
		const float t = reloj - a.t0;
		auto* tex = a.nombre ? TexArea(a.nombre) : nullptr;
		if(t >= AREA_DUR || !a.carta || !tex) {
			areas.erase(areas.begin() + i);
			continue;
		}
		// crece rapido al aparecer y se apaga al final
		const float crece = 0.7f + 0.3f * easeOutCubic(clamp01(t / 350.f));
		const float alfa = clamp01(t / 200.f) * (1 - clamp01((t - AREA_DUR + 450.f) / 450.f));
		const auto p = a.carta->curPos;
		const float r = 0.95f * crece;
		const vector2df q[4] = { Pantalla({ p.X - r, p.Y - r, 0.015f }), Pantalla({ p.X + r, p.Y - r, 0.015f }),
								 Pantalla({ p.X - r, p.Y + r, 0.015f }), Pantalla({ p.X + r, p.Y + r, 0.015f }) };
		const int n = std::min(AREA_COLS * AREA_FILAS - 1, (int)(t / 1000.f * AREA_FPS));
		const float cu = 1.f / AREA_COLS, cv = 1.f / AREA_FILAS;
		const irr::core::rectf uv((n % AREA_COLS) * cu, (n / AREA_COLS) * cv, (n % AREA_COLS + 1) * cu, (n / AREA_COLS + 1) * cv);
		const SColor c = escala(SColor(255, 255, 255, 255), alfa);
		const SColor cs[4] = { c, c, c, c };
		Quad4(tex, q, cs, true, uv);
		++i;
	}
}

namespace {
// ---------- destellos ----------
struct Chispa {
	vector2df pos;
	float vel, tam, retraso, fase;
};
struct Destello {
	ClientCard* carta;
	float t0;
	std::vector<Chispa> chispas;
};
std::vector<Destello> destellos;
constexpr float DESTELLO_DUR = 1300.f;
irr::video::ITexture* tChispa = nullptr;

} // namespace

void DibujarDestellos() {
	if(destellos.empty())
		return;
	if(!tChispa) {
		// estrella de 4 puntas con un poco de halo
		tChispa = CrearTextura(mainGame->driver, "fino_chispa", 128, 128, [](float x, float y) {
			const float ax = std::fabs(x), ay = std::fabs(y);
			const float brazos = std::exp(-ax * 16.f) * std::exp(-ay * 2.6f) + std::exp(-ay * 16.f) * std::exp(-ax * 2.6f);
			const float halo = std::exp(-(x * x + y * y) * 9.f) * 0.5f;
			return clamp01(brazos + halo) * clamp01(1 - std::sqrt(x * x + y * y));
		});
	}
	for(size_t i = 0; i < destellos.size();) {
		Destello& d = destellos[i];
		const float t = reloj - d.t0;
		vector2df c[4];
		if(t >= DESTELLO_DUR || !d.carta || !EsquinasCampo(d.carta, c)) {
			destellos.erase(destellos.begin() + i);
			continue;
		}
		const vector2df m = Centro(c);
		const float s = std::fabs(c[3].X - c[0].X) + 1; // ancho de la carta en pantalla
		// resplandor dorado al empezar
		Brillo(m, s * 2.4f, escala(SColor(255, 255, 235, 140), 0.55f * (1 - clamp01(t / 420.f))));
		for(const auto& ch : d.chispas) {
			const float u = clamp01((t - ch.retraso) / (DESTELLO_DUR - ch.retraso));
			if(u <= 0 || u >= 1)
				continue;
			const vector2df p(m.X + ch.pos.X * s, m.Y + ch.pos.Y * s - u * ch.vel * s);
			const float tam = ch.tam * s * std::sin(u * irr::core::PI) * (0.75f + 0.25f * std::sin(t / 1000.f * 25.f + ch.fase));
			QuadRotado(tChispa, p, tam, tam, 0, escala(SColor(255, 255, 248, 200), 1 - u * 0.5f), true);
		}
		++i;
	}
}

// ---------- rayo divino ----------
void RayoDivino(const vector2df campo[4], float t) {
	// aparece mientras la carta esta arriba, sigue al caer y se apaga despues del golpe
	const float a = clamp01((t - GRANDE_ENTRA) / 450.f) * (1 - clamp01((t - GRANDE_IMPACTO - 150.f) / 450.f));
	if(a <= 0)
		return;
	const vector2df m = Centro(campo);
	const float w = (std::fabs(campo[1].X - campo[0].X) + std::fabs(campo[3].X - campo[2].X)) * 0.5f + 1;
	const float pulso = 0.85f + 0.15f * std::sin(t / 1000.f * 9.f);
	const SColor oro(255, 255, 225, 140);
	// haz: de arriba de la pantalla hasta la zona, fuerte abajo
	for(int capa = 0; capa < 2; ++capa) {
		const float ancho = w * (capa ? 0.9f : 2.4f) * pulso;
		const vector2df q[4] = { { m.X - ancho / 2, 0 }, { m.X + ancho / 2, 0 }, { m.X - ancho / 2, m.Y }, { m.X + ancho / 2, m.Y } };
		const SColor c = escala(capa ? SColor(255, 255, 255, 240) : oro, a * (capa ? 0.9f : 0.6f));
		const SColor cs[4] = { c, c, c, c };
		Quad4(tRayo, q, cs, true, irr::core::rectf(0, 0, 1, 0.5f));
	}
	// charco de luz acostado en el tablero
	vector2df charco[4];
	for(int k = 0; k < 4; ++k)
		charco[k] = m + (campo[k] - m) * 2.2f;
	Quad(tBrillo, charco, escala(oro, a * 0.9f * pulso), true);
	Quad(tAnillo, charco, escala(oro, a * 0.5f), true);
	// motas que suben
	for(int k = 0; k < 14; ++k) {
		const float semilla = std::fmod(k * 0.618f * 7.13f, 1.f);
		const float fase = std::fmod(t / 1300.f + k / 14.f + semilla, 1.f);
		const vector2df p(m.X + (semilla - 0.5f) * w * 1.6f, m.Y - fase * w * 2.6f);
		Brillo(p, w * 0.14f, escala(SColor(255, 255, 245, 200), a * std::sin(fase * irr::core::PI)));
	}
}

namespace {
// ---------- fondos ----------
std::vector<std::string> fondos;
irr::video::ITexture* fondo_duelo = nullptr;
bool fondo_escogido = false;
int fondo_indice = -2; // -2 = arena animada GPU, -1 = fondo clasico EDOPro, 0..N-1 = fondos estaticos
float arena_turn_blend = 0.f;
float arena_battle_blend = 0.f;
irr::video::ITexture* tActivable = nullptr;
bool activable_buscado = false;

void CargarFondos() {
	if(!fondos.empty())
		return;
	for(auto& f : Utils::FindFiles(EPRO_TEXT("./textures/fino/fondos/"), { EPRO_TEXT("png"), EPRO_TEXT("jpg") }))
		fondos.push_back(Utils::ToUTF8IfNeeded(f));
}

void PonerFondo(int n) {
	if(n <= -2) {
		fondo_indice = -2;
		fondo_duelo = nullptr;
	} else if(n >= 0 && n < (int)fondos.size()) {
		fondo_indice = n;
		fondo_duelo = mainGame->driver->getTexture(("./textures/fino/fondos/" + fondos[fondo_indice]).data());
	} else {
		fondo_indice = -1;
		fondo_duelo = nullptr;
	}
}

} // namespace

void AreaActivar(ClientCard* pcard, uint32_t code) {
	if(mainGame->dInfo.isCatchingUp || !pcard || gGameConfig->quick_animation)
		return;
	if(pcard->location & (LOCATION_HAND | LOCATION_DECK | LOCATION_EXTRA))
		return; // desde la mano o el mazo no hay sitio en el tablero
	const auto* d = gDataManager->GetCardData(code);
	const uint32_t tipo = d ? d->type : 0;
	const char* nombre = (tipo & TYPE_TRAP) ? AlAzar(AREAS_TRAMPA) : (tipo & TYPE_SPELL) ? AlAzar(AREAS_MAGIA) : AlAzar(AREAS_MONSTRUO);
	std::lock_guard<std::mutex> lk(areas_mtx);
	areas.push_back({ pcard, nombre, reloj });
}

void Destellos(ClientCard* pcard) {
	if(!mainGame->dInfo.isInDuel || mainGame->dInfo.isCatchingUp || !pcard)
		return;
	for(auto& d : destellos)
		if(d.carta == pcard && reloj - d.t0 < 400.f)
			return; // ya esta brillando
	Destello d{ pcard, reloj, {} };
	for(int i = 0; i < 14; ++i)
		d.chispas.push_back({ { azar(-0.8f, 0.8f), azar(-0.4f, 0.6f) }, azar(0.6f, 1.4f), azar(0.16f, 0.34f), azar(0, 450.f), azar(0, 6.28f) });
	destellos.push_back(std::move(d));
}

bool DibujarFondoDuelo() {
	if(!mainGame->dInfo.isInDuel) {
		fondo_escogido = false;
		return false;
	}
	const bool gpuVfx = !gGameConfig || gGameConfig->ultra_duel_vfx;
	if(!fondo_escogido) {
		fondo_escogido = true;
		CargarFondos();
		if(gpuVfx)
			PonerFondo(-2); // por defecto: arena animada en GPU
		else
			PonerFondo((int)azar(0, (float)fondos.size() + 1));
	}
	if(fondo_indice == -2 && gpuVfx) {
		const auto& d = mainGame->dInfo;
		const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
		const bool turnoMio = (d.turn % 2 && d.isFirst) || (!(d.turn % 2) && !d.isFirst);
		const float targetTurn = turnoMio ? 0.f : 1.f;
		const bool enBatalla = EnFaseBatalla();
		const float targetBattle = enBatalla ? 1.f : 0.f;
		const float k = std::min(1.f, dt / 450.f);
		arena_turn_blend += (targetTurn - arena_turn_blend) * k;
		arena_battle_blend += (targetBattle - arena_battle_blend) * k;
		if(shaders::DrawDuelBackground(mainGame->driver, TiempoSegundos(), arena_turn_blend, arena_battle_blend))
			return true;
	}
	if(!fondo_duelo)
		return false;
	// cubre la ventana sin deformarse (los fondos son cuadrados)
	const auto pantalla = mainGame->driver->getScreenSize();
	const float W = (float)pantalla.Width, H = (float)pantalla.Height;
	const float k = std::min(W, H) / std::max(W, H);
	const irr::core::rectf uv = W >= H ? irr::core::rectf(0, 0.5f - k / 2, 1, 0.5f + k / 2) : irr::core::rectf(0.5f - k / 2, 0, 0.5f + k / 2, 1);
	const vector2df q[4] = { { 0, 0 }, { W, 0 }, { 0, H }, { W, H } };
	const SColor c(255, 255, 255, 255);
	const SColor cs[4] = { c, c, c, c };
	Quad4(fondo_duelo, q, cs, false, uv);
	return true;
}

// boton de la barra: alterna GPU Arena -> fondos estaticos -> fondo clasico EDOPro
void CambiarFondo() {
	CargarFondos();
	fondo_escogido = true;
	const bool gpuVfx = !gGameConfig || gGameConfig->ultra_duel_vfx;
	if(fondo_indice == -2) {
		PonerFondo(fondos.empty() ? -1 : 0);
	} else if(fondo_indice == -1) {
		PonerFondo(gpuVfx ? -2 : (fondos.empty() ? -1 : 0));
	} else if(fondo_indice + 1 < (int)fondos.size()) {
		PonerFondo(fondo_indice + 1);
	} else {
		PonerFondo(-1);
	}
}

// anillo de "se puede activar" (mazo, cementerio, zonas): circulo magico nuevo si esta, si no el de EDOPro
irr::video::ITexture* TexActivable(irr::video::ITexture* original) {
	if(!activable_buscado) {
		activable_buscado = true;
		if(std::ifstream("./textures/fino/activable.png").good())
			tActivable = mainGame->driver->getTexture("./textures/fino/activable.png");
	}
	return tActivable ? tActivable : original;
}

} // namespace fino
} // namespace ygo

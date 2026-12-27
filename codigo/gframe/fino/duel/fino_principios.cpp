#include "../fino_internal.h"

namespace ygo {
namespace fino {

// ---------------------------------------------------------------------------
// Principios de animacion (Disney) y leyes de diseno aplicados al movimiento de las cartas.
// Ver PRINCIPIOS.md en la raiz del proyecto: ahi se explica que hace cada parte.
// ---------------------------------------------------------------------------
namespace {
// un viaje de carta tal como lo pide EDOPro (lineal) y como lo dibujamos nosotros
struct Mov {
	irr::core::vector3df ini, rot_ini, dpos, drot;
	float total = 1;  // ms que dura
	int restante = 0; // ms que le quedaban tras el ultimo cuadro
	float altura = 0; // arco propio (si EDOPro no le puso uno)
	float largo = 0;  // distancia del viaje
};
std::unordered_map<const ClientCard*, Mov> movs;
// estado en el aire (para estirar la carta y dibujar su sombra)
struct EnVuelo { float p, z, largo; };
std::unordered_map<const ClientCard*, EnVuelo> vuelos;
// aterrizajes recientes (para aplastar la carta y levantar polvo)
std::unordered_map<const ClientCard*, float> aterrizajes; // reloj del aterrizaje

// 2 anticipacion + 6 frenado suave + 5 continuidad + 9 ritmo rapido:
// la carta se echa un poquito para atras, sale disparada (casi todo el camino en la primera mitad),
// se pasa un pelo del destino y se asienta. Son las poses clave del punto 4.
constexpr float P_IMPULSO = 0.12f;
float CurvaMov(float p) {
	if(p <= 0)
		return 0;
	if(p >= 1)
		return 1;
	if(p < P_IMPULSO)
		return -0.03f * std::sin(irr::core::PI * p / P_IMPULSO);
	const float x = (p - P_IMPULSO) / (1 - P_IMPULSO) - 1;
	const float c1 = 1.1f, c3 = c1 + 1;
	return 1 + c3 * x * x * x + c1 * x * x; // sale rapido y se pasa un poquito
}
// los giros (voltear, defensa) no se echan para atras: arrancan rapido y rebotan un pelo al final
float CurvaGiro(float p) {
	if(p <= 0)
		return 0;
	if(p >= 1)
		return 1;
	const float x = p - 1, c1 = 0.9f, c3 = c1 + 1;
	return 1 + c3 * x * x * x + c1 * x * x;
}
float Desde(float t0) { return reloj - t0; }
} // namespace

// reemplaza el avance lineal de EDOPro en Game::DrawCard
void MoverCarta(ClientCard* c, uint32_t movetime) {
	const int antes = c->aniFrame;
	c->curPos += c->dPos * (float)movetime; // la logica del juego sigue lineal
	c->curRot += c->dRot * (float)movetime;
	const float z_propio = ArcoAltura(c, (float)(antes - (int32_t)movetime));
	irr::core::vector3df pos = c->curPos, rot = c->curRot;
	float z = z_propio;
	if(!AnimOff() && antes > 0) {
		auto it = movs.find(c);
		if(it == movs.end() || it->second.restante != antes || !it->second.dpos.equals(c->dPos) || !it->second.drot.equals(c->dRot)) {
			Mov m;
			m.ini = c->curPos - c->dPos * (float)movetime;
			m.rot_ini = c->curRot - c->dRot * (float)movetime;
			m.dpos = c->dPos;
			m.drot = c->dRot;
			m.total = (float)antes;
			m.largo = (c->dPos * (float)antes).getLength();
			// 7 arcos: todo viaje largo va en curva (si EDOPro no le dio ya su arco)
			m.altura = (m.largo > 0.6f && z_propio == 0) ? std::min(m.largo * 0.1f, 0.85f) : 0;
			it = movs.insert_or_assign(c, m).first;
		}
		Mov& m = it->second;
		m.restante = antes - (int)movetime;
		const float p = clamp01(1 - m.restante / m.total);
		pos = m.ini + m.dpos * (m.total * CurvaMov(p));
		rot = m.rot_ini + m.drot * (m.total * CurvaGiro(p));
		if(m.altura > 0)
			z += m.altura * std::sin(irr::core::PI * std::pow(p, 0.7f)); // sube rapido, cae con peso
		vuelos[c] = { p, z, m.largo };
		if(m.restante <= 0) {
			if(m.largo > 0.8f && (c->location & (LOCATION_MZONE | LOCATION_SZONE)))
				aterrizajes[c] = reloj;
			movs.erase(it);
			vuelos.erase(c);
		}
	}
	c->mTransform.setTranslation(pos + irr::core::vector3df(0, 0, z));
	c->mTransform.setRotationRadians(rot);
}

// 1 estirar y aplastar: en el aire la carta se estira un poquito y al caer se aplasta y rebota
void DeformarCarta(const ClientCard* c, float* m16) {
	if(AnimOff())
		return;
	float sx = 1, sy = 1;
	auto v = vuelos.find(c);
	if(v != vuelos.end() && v->second.largo > 0.6f) {
		const float e = std::sin(irr::core::PI * clamp01(v->second.p));
		sx = 1 - 0.035f * e;
		sy = 1 + 0.07f * e;
		const float alza = 1 + 0.05f * e; // 11 volumen: se acerca a la camara al subir
		sx *= alza;
		sy *= alza;
	}
	auto a = aterrizajes.find(c);
	if(a != aterrizajes.end()) {
		const float t = Desde(a->second);
		if(t > 320) {
			aterrizajes.erase(a);
		} else {
			// resorte amortiguado: aplasta, se estira un poco y se asienta
			const float e = std::exp(-t / 85.f) * std::cos(t / 48.f);
			sx *= 1 + 0.08f * e;
			sy *= 1 - 0.08f * e;
		}
	}
	if(sx == 1 && sy == 1)
		return;
	irr::core::matrix4 M, S;
	std::memcpy(M.pointer(), m16, sizeof(float) * 16);
	S.setScale(irr::core::vector3df(sx, sy, 1));
	M = M * S;
	std::memcpy(m16, M.pointer(), sizeof(float) * 16);
}

namespace {
// 11 volumen + 8 accion secundaria: sombra que se separa de la carta cuando vuela y polvo al aterrizar
void DibujarSombrasVuelo() {
	if(AnimOff())
		return;
	for(auto& [c, v] : vuelos) {
		if(v.z < 0.08f || !(c->curAlpha > 30))
			continue;
		irr::core::vector3df base = c->mTransform.getTranslation();
		base.Z -= v.z;
		const vector2df m = Pantalla(base);
		const vector2df lado = Pantalla(base + irr::core::vector3df(0.4f, 0, 0));
		const float w = std::fabs(lado.X - m.X) * 2 + 4;
		const float lejos = clamp01(v.z / 1.6f);
		const float a = (1 - lejos * 0.6f) * 0.55f;
		alfa_textura = true;
		QuadRotado(tBrillo, m, w * (1.4f + lejos * 0.8f), w * (1.9f + lejos * 0.9f), 0, SColor((irr::u32)(255 * a), 0, 0, 0), false);
		alfa_textura = false;
	}
	for(auto& [c, t0] : aterrizajes) {
		const float t = Desde(t0);
		if(t > 420)
			continue;
		const float p = t / 420.f;
		const irr::core::vector3df pos = c->mTransform.getTranslation();
		const vector2df m = Pantalla(pos);
		const vector2df lado = Pantalla(pos + irr::core::vector3df(0.4f, 0, 0));
		const float w = std::fabs(lado.X - m.X) * 2 + 4;
		// polvito que se abre en anillo alrededor de la carta
		AroPlano(tAnillo, m, w * (0.7f + 0.6f * easeOutCubic(p)), escala(SColor(255, 210, 205, 190), 0.45f * (1 - p)));
		for(int k = 0; k < 8; ++k) {
			const float ang = k * irr::core::PI * 0.25f + 0.3f;
			const float r = w * (0.55f + 0.7f * easeOutCubic(p));
			Brillo({ m.X + std::cos(ang) * r, m.Y + std::sin(ang) * r * 0.62f }, w * 0.22f * (1 - p * 0.5f), escala(SColor(255, 200, 190, 170), 0.35f * (1 - p)));
		}
	}
}

// 3 puesta en escena: durante un ataque el tablero se apaga un poco y las cartas resaltan
float foco_escena = 0;
void DibujarFocoEscena(float dt) {
	const bool atacando = AtaqueEnCurso();
	const float meta = (atacando && !AnimOff()) ? 1.f : 0.f;
	foco_escena += (meta - foco_escena) * clamp01(dt / (meta > foco_escena ? 90.f : 220.f));
	if(foco_escena < 0.01f)
		return;
	const auto sz = mainGame->driver->getScreenSize();
	const SColor c((irr::u32)(110 * foco_escena), 0, 0, 8);
	RectV(0, 0, (float)sz.Width, (float)sz.Height, c, c);
}
} // namespace

void DibujarPrincipiosCampo() {
	static float ult = 0;
	const float dt = std::min(50.f, std::max(0.f, reloj - ult));
	ult = reloj;
	DibujarFocoEscena(dt);
	DibujarSombrasVuelo();
}

void ReiniciarPrincipios() {
	movs.clear();
	vuelos.clear();
	aterrizajes.clear();
	foco_escena = 0;
}

} // namespace fino
} // namespace ygo

// ============================================================================
// Animaciones del duelo, segunda tanda (se incluye despues de fino_anim.inc):
// rotura al destruir, electricidad al negar, objetivo azul, barajar, revelar,
// equipos enlazados, resplandor de cartas boca abajo, fases sobre el tablero,
// moneda y dado 3D, flecha de ataque y explosiones. Ademas atributos y caras.
// ============================================================================
namespace {
irr::video::ITexture* tAtrib = nullptr;
irr::video::ITexture* tCaras = nullptr;
irr::video::ITexture* tPiedra = nullptr;
irr::video::ITexture* tBotonGris = nullptr;
irr::video::ITexture* tBotonOro = nullptr;
bool tex2_probado = false;
void Texturas2() {
	if(tex2_probado)
		return;
	tex2_probado = true;
	tAtrib = mainGame->driver->getTexture("./textures/fino/atributos.png");
	tCaras = mainGame->driver->getTexture("./textures/fino/caras.png");
	tPiedra = mainGame->driver->getTexture("./textures/fino/piedra.png");
	tBotonGris = mainGame->driver->getTexture("./textures/fino/boton_gris.png");
	tBotonOro = mainGame->driver->getTexture("./textures/fino/boton_oro.png");
}
void Celda(irr::video::ITexture* t, int cols, int filas, int idx, float cx, float cy, float tam, SColor c) {
	if(!t || idx < 0)
		return;
	const float du = 1.f / cols, dv = 1.f / filas, u0 = (idx % cols) * du, v0 = (idx / cols) * dv;
	const vector2df q[4] = { { cx - tam / 2, cy - tam / 2 }, { cx + tam / 2, cy - tam / 2 }, { cx - tam / 2, cy + tam / 2 }, { cx + tam / 2, cy + tam / 2 } };
	const SColor cs[4] = { c, c, c, c };
	alfa_textura = true;
	Quad4(t, q, cs, false, irr::core::rectf(u0 + 0.002f, v0 + 0.002f, u0 + du - 0.002f, v0 + dv - 0.002f));
	alfa_textura = false;
}
int caras_jugador[2] = { -1, -1 };
constexpr int NUM_CARAS = 26;

// ---------------------------------------------------------------------------
// carta que se rompe en pedazos
struct Pieza { vector2df c[4]; vector2df centro, vel; float vang; irr::core::rectf uv; };
struct Rotura { irr::video::ITexture* tex; std::vector<Pieza> piezas; float t, dur; vector2df m; float alto; };
std::vector<Rotura> roturas;
struct RoturaPend { ClientCard* carta; uint32_t code; bool cara; int dueno; };
std::vector<RoturaPend> roturas_pend;

vector2df Bilineal(const vector2df q[4], float u, float v) {
	return q[0] * ((1 - u) * (1 - v)) + q[1] * (u * (1 - v)) + q[2] * ((1 - u) * v) + q[3] * (u * v);
}

void CrearRotura(const RoturaPend& rp) {
	vector2df q[4];
	if(!EsquinasCampo(rp.carta, q))
		return;
	Rotura r{};
	r.tex = rp.cara ? mainGame->imageManager.GetTextureCard(rp.code, imgType::ART) : mainGame->imageManager.tCover[rp.dueno & 1];
	r.t = 0;
	r.dur = 1150;
	r.m = Centro(q);
	r.alto = std::fabs(q[2].Y - q[0].Y) + 1;
	const int nx = 4, ny = 5;
	// rejilla con los puntos de adentro movidos al azar: pedazos irregulares
	vector2df red[nx + 1][ny + 1];
	float us[nx + 1][ny + 1], vs[nx + 1][ny + 1];
	for(int i = 0; i <= nx; ++i)
		for(int j = 0; j <= ny; ++j) {
			float u = (float)i / nx, v = (float)j / ny;
			if(i > 0 && i < nx) u += azar(-0.08f, 0.08f);
			if(j > 0 && j < ny) v += azar(-0.06f, 0.06f);
			us[i][j] = u;
			vs[i][j] = v;
			red[i][j] = Bilineal(q, u, v);
		}
	for(int i = 0; i < nx; ++i)
		for(int j = 0; j < ny; ++j) {
			Pieza p{};
			p.c[0] = red[i][j]; p.c[1] = red[i + 1][j]; p.c[2] = red[i][j + 1]; p.c[3] = red[i + 1][j + 1];
			p.centro = Centro(p.c);
			const vector2df fuera = p.centro - r.m;
			p.vel = fuera * 0.0042f + vector2df(azar(-0.08f, 0.08f), azar(-0.32f, -0.12f)) * (r.alto / 180.f);
			p.vang = azar(-0.006f, 0.006f);
			p.uv = irr::core::rectf(us[i][j], vs[i][j], us[i + 1][j + 1], vs[i + 1][j + 1]);
			r.piezas.push_back(p);
		}
	roturas.push_back(r);
	// chispas blancas
	for(int k = 0; k < 26; ++k) {
		Particula pt{};
		pt.pos = r.m;
		const float ang = azar(0, irr::core::PI * 2), v = azar(0.25f, 0.8f) * r.alto / 160.f;
		pt.vel = vector2df(std::cos(ang) * v, std::sin(ang) * v);
		pt.vida = pt.vida_max = azar(350, 700);
		pt.tam = r.alto * azar(0.05f, 0.1f);
		pt.gravedad = 0.0012f * r.alto / 160.f;
		pt.color = SColor(255, 255, 240, 200);
		pt.raya = true;
		E.particulas.push_back(pt);
	}
}

void DibujarRoturas(float dt) {
	for(const auto& rp : roturas_pend)
		CrearRotura(rp);
	roturas_pend.clear();
	const float H = (float)mainGame->driver->getScreenSize().Height;
	for(auto it = roturas.begin(); it != roturas.end();) {
		auto& r = *it;
		r.t += dt;
		if(r.t >= r.dur) {
			it = roturas.erase(it);
			continue;
		}
		const float quieto = 110.f; // primero se agrieta, luego vuela
		const float tv = std::max(0.f, r.t - quieto);
		const float a = 1 - clamp01((r.t - r.dur * 0.45f) / (r.dur * 0.55f));
		const float g = H * 0.0000022f;
		if(r.t < 220)
			Brillo(r.m, r.alto * 2.2f, escala(SColor(255, 255, 250, 230), 0.8f * (1 - r.t / 220.f)));
		for(auto& p : r.piezas) {
			const vector2df d = p.vel * tv + vector2df(0, 0.5f * g * tv * tv);
			const float ang = p.vang * tv;
			const float cs = std::cos(ang), sn = std::sin(ang);
			vector2df c[4];
			for(int k = 0; k < 4; ++k) {
				vector2df l = (p.c[k] - p.centro) * (r.t < quieto ? 0.97f : 0.94f);
				c[k] = p.centro + d + vector2df(l.X * cs - l.Y * sn, l.X * sn + l.Y * cs);
			}
			const SColor col((irr::u32)(255 * a), 255, 255, 255);
			const SColor cols[4] = { col, col, col, col };
			if(r.tex)
				Quad4(r.tex, c, cols, false, p.uv);
			// filo de luz en los bordes de cada pedazo
			if(r.t < 400) {
				const SColor b = escala(SColor(255, 255, 245, 220), 0.3f * (1 - r.t / 400.f));
				const SColor bs[4] = { b, b, b, b };
				Quad4(tBlanco, c, bs, true);
			}
		}
		++it;
	}
}

// ---------------------------------------------------------------------------
// electricidad sobre la carta negada
struct Rayo { ClientCard* carta; float t, dur; };
std::vector<Rayo> rayos;

void Relampago(vector2df a, vector2df b, float grosor, SColor col, unsigned semilla) {
	std::mt19937 g(semilla);
	std::uniform_real_distribution<float> d(-1.f, 1.f);
	const int n = 7;
	vector2df prev = a;
	const vector2df dir = b - a;
	vector2df nrm(-dir.Y, dir.X);
	nrm.normalize();
	const float largo = dir.getLength();
	for(int i = 1; i <= n; ++i) {
		const float k = (float)i / n;
		vector2df p = a + dir * k;
		if(i < n)
			p += nrm * (d(g) * largo * 0.12f);
		const vector2df m = (prev + p) * 0.5f;
		const vector2df s = p - prev;
		const float ang = std::atan2(s.Y, s.X) + irr::core::PI / 2;
		QuadRotado(tBrillo, m, grosor * 3.f, s.getLength() * 1.15f, ang, escala(col, 0.6f), true);
		QuadRotado(tBlanco, m, grosor * 0.35f, s.getLength(), ang, SColor(255, 235, 245, 255), true);
		prev = p;
	}
}

void DibujarRayos(float dt) {
	for(auto it = rayos.begin(); it != rayos.end();) {
		it->t += dt;
		if(it->t >= it->dur) {
			it = rayos.erase(it);
			continue;
		}
		vector2df q[4];
		if(!EsquinasCampo(it->carta, q)) {
			++it;
			continue;
		}
		const vector2df m = Centro(q);
		const float alto = std::fabs(q[2].Y - q[0].Y) + 1;
		const float p = it->t / it->dur;
		const float a = std::min(1.f, p * 8) * std::min(1.f, (1 - p) * 3);
		const unsigned cuadro = (unsigned)(it->t / 55.f);
		const float parpadeo = (cuadro % 3 == 0) ? 1.f : 0.6f;
		// la carta se apaga y se ve "en corto"
		const SColor oscuro((irr::u32)(185 * a), 5, 5, 20);
		const SColor co[4] = { oscuro, oscuro, oscuro, oscuro };
		Quad4(tBlanco, q, co, false);
		const SColor azul(255, 120, 190, 255);
		vector2df o[4];
		for(int k = 0; k < 4; ++k)
			o[k] = m + (q[k] - m) * 1.18f;
		Quad(tAura, o, escala(azul, a * 0.8f * parpadeo), true);
		for(int k = 0; k < 7; ++k) {
			std::mt19937 g(cuadro * 7919u + k * 131u + (unsigned)(size_t)it->carta);
			std::uniform_real_distribution<float> d(0.f, 1.f);
			vector2df a0, b0;
			if(k < 4) { // cruzan la carta
				a0 = Bilineal(q, d(g), d(g) * 0.25f);
				b0 = Bilineal(q, d(g), 0.75f + d(g) * 0.25f);
			} else { // saltan hacia afuera
				a0 = Bilineal(q, d(g), d(g));
				const float ang = d(g) * irr::core::PI * 2;
				b0 = m + vector2df(std::cos(ang), std::sin(ang)) * alto * (0.75f + d(g) * 0.4f);
			}
			Relampago(a0, b0, alto * 0.03f, escala(azul, a * parpadeo), cuadro * 31u + k);
		}
		Brillo(m, alto * 2.4f, escala(azul, 0.6f * a * parpadeo));
		if(cuadro % 4 == 0)
			Quad(tBlanco, q, escala(SColor(255, 200, 230, 255), 0.5f * a), true);
		++it;
	}
}

// ---------------------------------------------------------------------------
// objetivo: la carta titila en azul
struct Parpadeo { ClientCard* carta; float t, dur; };
std::vector<Parpadeo> parpadeos;

void DibujarParpadeos(float dt) {
	for(auto it = parpadeos.begin(); it != parpadeos.end();) {
		it->t += dt;
		if(it->t >= it->dur) {
			it = parpadeos.erase(it);
			continue;
		}
		vector2df q[4];
		if(EsquinasCampo(it->carta, q)) {
			const vector2df m = Centro(q);
			const float b = 0.5f - 0.5f * std::cos(it->t / it->dur * irr::core::PI * 6.f);
			const SColor azul(255, 60, 150, 255);
			vector2df o[4];
			for(int k = 0; k < 4; ++k)
				o[k] = m + (q[k] - m) * 1.22f;
			Quad(tAura, o, escala(azul, b), true);
			Quad(tAura, o, escala(azul, b), true);
			Quad(tBlanco, q, escala(azul, 0.6f * b), true);
			Brillo(m, std::fabs(q[2].Y - q[0].Y) * 2.f, escala(azul, 0.5f * b));
		}
		++it;
	}
}

// ---------------------------------------------------------------------------
// barajar en 3D: el mazo se parte en dos, las mitades se levantan inclinadas y se intercalan cayendo
std::unordered_map<const ClientCard*, int> ocultas; // cartas reales que no se dibujan mientras se anima su doble
struct Barajeo { std::vector<ClientCard*> cartas; irr::core::matrix4 M; float paso = 0.01f, t = 0, dur = 0; int jugador = 0; bool activo = false; } BJ;

void EsquinasMundo(const irr::core::matrix4& M, irr::core::vector3df off, float giro, vector2df out[4], float esc = 1.f) {
	const auto& vf = matManager.vCardFront;
	const float cs = std::cos(giro), sn = std::sin(giro);
	for(int i = 0; i < 4; ++i) {
		irr::core::vector3df p = vf[i].Pos * esc;
		p = irr::core::vector3df(p.X * cs - p.Y * sn, p.X * sn + p.Y * cs, p.Z);
		M.transformVect(p);
		out[i] = Pantalla(p + off);
	}
}

void TerminarBarajeo() {
	for(auto c : BJ.cartas)
		ocultas.erase(c);
	BJ.cartas.clear();
	BJ.activo = false;
}

void DibujarBarajeo(float dt) {
	if(!BJ.activo)
		return;
	BJ.t += dt;
	if(BJ.t >= BJ.dur) {
		TerminarBarajeo();
		return;
	}
	auto tex = mainGame->imageManager.tCover[BJ.jugador & 1];
	const float H = (float)mainGame->driver->getScreenSize().Height;
	const int N = 14;
	struct C { float z; irr::core::vector3df off; float giro; };
	std::vector<C> cs;
	const float ciclo = BJ.dur / 2.f;
	const float p = std::fmod(BJ.t, ciclo) / ciclo;
	const float sep = easeOutCubic(clamp01(p / 0.28f));
	for(int i = 0; i < N; ++i) {
		const int h = i / 2;
		const float lado = (i % 2) ? 1.f : -1.f;
		const float cae_ini = 0.36f + 0.46f * i / (N - 1);
		const float cae = clamp01((p - cae_ini) / 0.12f);
		const float e = cae * cae * (3 - 2 * cae);
		const float abierto = sep * (1 - e);
		const float zr = (i - (N - 1)) * BJ.paso;                  // su lugar en el mazo
		const float zm = (h * 2 - (N - 1)) * BJ.paso + 0.5f + h * 0.016f; // en la mitad levantada
		C c;
		c.off = irr::core::vector3df(lado * 0.66f * abierto, -0.05f * abierto, zr + (zm - zr) * abierto + std::sin(irr::core::PI * cae) * 0.14f);
		c.giro = lado * 0.3f * abierto;
		c.z = c.off.Z;
		cs.push_back(c);
	}
	std::sort(cs.begin(), cs.end(), [](const C& a, const C& b) { return a.z < b.z; });
	Brillo(Pantalla(BJ.M.getTranslation()), H * 0.2f, escala(SColor(255, 255, 205, 120), 0.22f * sep));
	for(const auto& c : cs) {
		vector2df q[4], s[4];
		EsquinasMundo(BJ.M, c.off, c.giro, s, 1.05f);
		Quad(tBlanco, s, SColor(150, 0, 0, 0), false); // canto oscuro: se ve cada carta del mazo
		EsquinasMundo(BJ.M, c.off, c.giro, q);
		if(tex)
			Quad(tex, q, SColor(255, 255, 255, 255), false);
	}
}

// ---------------------------------------------------------------------------
// revelar: la carta en grande en el centro de la pantalla
struct Revela { uint32_t code = 0; float t = 0, dur = 0; bool activo = false; } RV;

void DibujarRevela(float dt) {
	if(!RV.activo)
		return;
	RV.t += dt;
	if(RV.t >= RV.dur) {
		RV.activo = false;
		return;
	}
	const auto sz = mainGame->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float t = RV.t;
	const float ent = clamp01(t / 320.f), sal = clamp01((t - (RV.dur - 260.f)) / 260.f);
	const float vis = ent * (1 - sal);
	{
		const vector2df v[4] = { { 0, 0 }, { W, 0 }, { 0, H }, { W, H } };
		const SColor c((irr::u32)(120 * vis), 0, 0, 0);
		const SColor cs[4] = { c, c, c, c };
		Quad4(tBlanco, v, cs, false);
	}
	auto tex = mainGame->imageManager.GetTextureCard(RV.code, imgType::ART);
	const float ch = H * 0.56f, cw = ch * CARD_IMG_WIDTH_F / CARD_IMG_HEIGHT_F;
	const float giro = std::cos((1 - easeOutCubic(ent)) * irr::core::PI * 0.5f); // da la vuelta al aparecer
	const float esc = 0.75f + 0.25f * easeOutBack(ent);
	const vector2df c(W * 0.5f, H * 0.48f - (1 - ent) * H * 0.05f);
	QuadRotado(tAura, c, cw * 1.32f * esc * giro, ch * 1.25f * esc, 0, escala(SColor(255, 255, 210, 90), vis * (0.75f + 0.25f * std::sin(t / 90.f))), true);
	if(tex)
		QuadRotado(tex, c, cw * esc * giro, ch * esc, 0, SColor((irr::u32)(255 * vis), 255, 255, 255), false);
	const float b = clamp01((t - 260.f) / 500.f);
	if(b > 0 && b < 1)
		QuadRotado(tBrillo, vector2df(c.X + (b - 0.5f) * cw * 1.2f, c.Y), cw * 0.3f, ch * 1.05f, 0.35f, escala(SColor(255, 255, 255, 255), 0.5f * vis * std::sin(b * irr::core::PI)), true);
}

// ---------------------------------------------------------------------------
// persistentes: equipos enlazados y resplandor de las cartas boca abajo
void DibujarPersistentes() {
	const float seg = reloj / 1000.f;
	for(int p = 0; p < 2; ++p) {
		for(int z = 0; z < 2; ++z) {
			const auto& zona = z == 0 ? mainGame->dField.mzone[p] : mainGame->dField.szone[p];
			for(size_t i = 0; i < zona.size(); ++i) {
				ClientCard* pc = zona[i];
				if(!pc || pc->is_moving || HidesCard(pc))
					continue;
				vector2df q[4];
				if(!EsquinasCampo(pc, q))
					continue;
				const vector2df m = Centro(q);
				const float alto = std::fabs(q[2].Y - q[0].Y) + 1;
				if(pc->equipTarget && !pc->equipTarget->is_moving) {
					// equipo: las dos cartas brillan del mismo color y un hilo de luz las une
					vector2df q2[4];
					if(EsquinasCampo(pc->equipTarget, q2)) {
						const vector2df m2 = Centro(q2);
						const SColor oro(255, 255, 200, 70);
						const float r = 0.6f + 0.4f * std::sin(seg * 3.f + i);
						vector2df o[4], o2[4];
						for(int k = 0; k < 4; ++k) {
							o[k] = m + (q[k] - m) * 1.16f;
							o2[k] = m2 + (q2[k] - m2) * 1.16f;
						}
						Quad(tAura, o, escala(oro, 0.95f * r), true);
						Quad(tAura, o2, escala(oro, 0.95f * r), true);
						Quad(tBlanco, q, escala(oro, 0.18f * r), true);
						Quad(tBlanco, q2, escala(oro, 0.18f * r), true);
						const vector2df s = m2 - m;
						const float ang = std::atan2(s.Y, s.X) + irr::core::PI / 2;
						for(int k = 0; k < 3; ++k)
							QuadRotado(tBrillo, m + s * (0.25f + k * 0.25f), alto * 0.35f, s.getLength() * 0.7f, ang, escala(oro, 0.7f * r), true);
						QuadRotado(tBlanco, (m + m2) * 0.5f, alto * 0.035f, s.getLength(), ang, escala(SColor(255, 255, 235, 170), r), true);
						// chispas que viajan por el hilo
						for(int k = 0; k < 3; ++k) {
							const float f = std::fmod(seg * 0.8f + k / 3.f, 1.f);
							Brillo(m + s * f, alto * 0.4f, escala(SColor(255, 255, 240, 190), std::sin(f * irr::core::PI)));
						}
					}
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------
// fases: botones redondos pegados al tablero, a la derecha
uint16_t fase_actual = 0;
struct DiscoFase { vector2df c; float r; irr::gui::IGUIButton* boton; };
DiscoFase discos[6];
int fase_apretada = -1;
const wchar_t* const NOMBRES_FASE[6] = { L"DP", L"SP", L"M1", L"BP", L"M2", L"EP" };

int IndiceFase(uint16_t f) {
	if(f & PHASE_DRAW) return 0;
	if(f & PHASE_STANDBY) return 1;
	if(f & PHASE_MAIN1) return 2;
	if(f & (PHASE_BATTLE_START | PHASE_BATTLE_STEP | PHASE_DAMAGE | PHASE_DAMAGE_CAL | PHASE_BATTLE)) return 3;
	if(f & PHASE_MAIN2) return 4;
	if(f & PHASE_END) return 5;
	return -1;
}

bool FaseUsable(int i) {
	auto b = discos[i].boton;
	return b && b->isVisible() && b->isEnabled();
}

void DibujarFases() {
	auto g = mainGame;
	OcultarOriginal(g->wPhase);
	const int actual = IndiceFase(fase_actual);
	const auto raton = g->device->getCursorControl()->getPosition();
	irr::gui::IGUIButton* botones[6] = { nullptr, nullptr, nullptr, g->btnBP, g->btnM2, g->btnEP };
	const float seg = reloj / 1000.f;
	for(int i = 0; i < 6; ++i) {
		const float x = 8.38f, y = -1.6f + i * 0.64f, r = 0.25f;
		const vector2df q[4] = { Pantalla({ x - r, y - r, 0.02f }), Pantalla({ x + r, y - r, 0.02f }), Pantalla({ x - r, y + r, 0.02f }), Pantalla({ x + r, y + r, 0.02f }) };
		const vector2df c = Centro(q);
		const float rad = std::fabs(q[1].X - q[0].X) * 0.5f;
		discos[i] = { c, rad, botones[i] };
		const bool usable = FaseUsable(i) && i != actual;
		const bool encima = usable && (raton.X - c.X) * (raton.X - c.X) + (raton.Y - c.Y) * (raton.Y - c.Y) < rad * rad;
		auto Escalar = [&](float k, vector2df o[4]) { for(int j = 0; j < 4; ++j) o[j] = c + (q[j] - c) * k; };
		vector2df o[4];
		if(auto tm = TexMedalla("fase_" + std::to_string(i))) {
			// medalla de la fase, acostada sobre el campo
			alfa_textura = true;
			Escalar(1.24f, o);
			Quad(tDisco, o, SColor(170, 0, 0, 0), false);
			alfa_textura = false;
			if(i == actual) {
				const float lat = 0.6f + 0.4f * std::sin(seg * 4.f);
				Brillo(c, rad * 4.2f, escala(SColor(255, 255, 190, 50), 0.55f * lat));
				for(int k = 0; k < 9; ++k) {
					const float f = std::fmod(seg * 0.7f + k / 9.f, 1.f);
					const float ox = std::sin(k * 2.3f + seg) * rad * 0.8f;
					Brillo(vector2df(c.X + ox, c.Y - f * rad * 2.6f), rad * 0.35f, escala(SColor(255, 255, 220, 120), std::sin(f * irr::core::PI)));
				}
			} else if(encima)
				Brillo(c, rad * 3.f, escala(SColor(255, 255, 196, 60), 0.45f));
			Escalar(i == actual ? 1.22f : 1.12f, o);
			alfa_textura = true;
			const irr::u32 v = i == actual || encima ? 255 : (usable ? 205 : 110);
			Quad(tm, o, SColor(255, v, v, v), false);
			if(i == actual)
				Quad(tm, o, escala(SColor(255, 255, 255, 255), 0.18f + 0.12f * std::sin(seg * 4.f)), true);
			alfa_textura = false;
			continue;
		}
		// base hundida y aro de acero
		alfa_textura = true;
		Escalar(1.22f, o);
		Quad(tDisco, o, SColor(255, 8, 8, 10), false);
		Escalar(1.12f, o);
		Quad(tAro, o, SColor(255, 170, 172, 178), false);
		Escalar(0.96f, o);
		if(i == actual) {
			Quad(tDisco, o, SColor(255, 245, 185, 35), false);
			alfa_textura = false;
			Escalar(0.6f, o);
			Quad(tDisco, o, escala(SColor(255, 255, 245, 190), 0.55f), true);
			const float lat = 0.6f + 0.4f * std::sin(seg * 4.f);
			Brillo(c, rad * 4.2f, escala(SColor(255, 255, 190, 50), 0.5f * lat));
			// aro dorado que respira alrededor
			Escalar(1.2f + 0.35f * (1 - lat), o);
			Quad(tAro, o, escala(SColor(255, 255, 196, 50), 0.55f * lat), true);
			// particulas doradas que suben
			for(int k = 0; k < 9; ++k) {
				const float f = std::fmod(seg * 0.7f + k / 9.f, 1.f);
				const float ox = std::sin(k * 2.3f + seg) * rad * 0.8f;
				Brillo(vector2df(c.X + ox, c.Y - f * rad * 2.6f), rad * 0.35f, escala(SColor(255, 255, 220, 120), std::sin(f * irr::core::PI)));
			}
		} else {
			Quad(tDisco, o, encima ? SColor(255, 120, 122, 128) : (usable ? SColor(255, 88, 90, 96) : SColor(255, 52, 53, 57)), false);
			alfa_textura = false;
			Escalar(0.55f, o);
			Quad(tDisco, o, escala(SColor(255, 255, 255, 255), 0.08f), true);
		}
		if(fMini) {
			const std::wstring s = NOMBRES_FASE[i];
			const int w = AnchoTexto(fMini, s);
			const SColor ct = i == actual ? SColor(255, 40, 28, 5) : (usable ? SColor(255, 235, 235, 238) : SColor(255, 150, 150, 155));
			fMini->drawustring(irr::core::ustring(s.c_str()), irr::core::recti((int)(c.X - w / 2.f), (int)(c.Y - rad), (int)(c.X + w / 2.f + 2), (int)(c.Y + rad)), ct, false, true);
		}
	}
}

int DiscoBajo(irr::core::vector2di p) {
	for(int i = 0; i < 6; ++i) {
		const auto& d = discos[i];
		if(d.r > 0 && (p.X - d.c.X) * (p.X - d.c.X) + (p.Y - d.c.Y) * (p.Y - d.c.Y) < d.r * d.r)
			return i;
	}
	return -1;
}

// ---------------------------------------------------------------------------
// moneda y dado
struct Lanzamiento { bool activo = false, dado = false; std::vector<int> res; float t = 0, dur = 0; } LZ;

// dado de marfil con aristas redondeadas: luz suave por vertice, bisel y puntos hundidos pegados a cada cara
void Cubo(vector2df c, float tam, float ax, float ay, float az, float alfa) {
	// caras: normal y valor (+Z:1, -Z:6, +X:2, -X:5, +Y:3, -Y:4)
	struct Cara { irr::core::vector3df n, u, v; int val; };
	const Cara caras[6] = {
		{ { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }, 1 }, { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 }, 6 },
		{ { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, 2 }, { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, 5 },
		{ { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, 3 }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, 4 } };
	auto rot = [&](irr::core::vector3df p) {
		// giro propio (Z, Y, X) y luego una inclinacion fija leve para que se note el volumen
		float x = p.X * std::cos(az) - p.Y * std::sin(az), y = p.X * std::sin(az) + p.Y * std::cos(az);
		p.X = x; p.Y = y;
		x = p.X * std::cos(ay) + p.Z * std::sin(ay);
		float z = -p.X * std::sin(ay) + p.Z * std::cos(ay);
		p.X = x; p.Z = z;
		y = p.Y * std::cos(ax) - p.Z * std::sin(ax);
		z = p.Y * std::sin(ax) + p.Z * std::cos(ax);
		p.Y = y; p.Z = z;
		const float ty = -0.36f, tx = 0.34f;
		x = p.X * std::cos(ty) + p.Z * std::sin(ty); z = -p.X * std::sin(ty) + p.Z * std::cos(ty);
		p.X = x; p.Z = z;
		y = p.Y * std::cos(tx) - p.Z * std::sin(tx); z = p.Y * std::sin(tx) + p.Z * std::cos(tx);
		p.Y = y; p.Z = z;
		return p;
	};
	auto proy = [&](irr::core::vector3df p) { const float k = 5.f / (5.f - p.Z); return vector2df(c.X + p.X * tam * k, c.Y - p.Y * tam * k); };
	irr::core::vector3df L(-0.45f, 0.6f, 0.66f);
	L.normalize();
	irr::core::vector3df Hl = L + irr::core::vector3df(0, 0, 1);
	Hl.normalize();
	auto Luz = [&](irr::core::vector3df n) {
		n.normalize();
		const float d = std::max(0.f, n.dotProduct(L));
		const float s = std::pow(std::max(0.f, n.dotProduct(Hl)), 24.f);
		return std::min(1.25f, 0.34f + 0.7f * d + 0.5f * s);
	};
	auto Marfil = [&](float l, float k) {
		return SColor((irr::u32)(255 * alfa), (irr::u32)std::min(255.f, 250 * l * k), (irr::u32)std::min(255.f, 243 * l * k), (irr::u32)std::min(255.f, 226 * l * k));
	};
	struct Visible { int i; float z; };
	std::vector<Visible> vis;
	for(int i = 0; i < 6; ++i) {
		const auto n = rot(caras[i].n);
		if(n.Z > -0.05f)
			vis.push_back({ i, n.Z });
	}
	std::sort(vis.begin(), vis.end(), [](const Visible& a, const Visible& b) { return a.z < b.z; });
	static const float pips[7][6][2] = {
		{}, { { 0, 0 } }, { { -0.5f, -0.5f }, { 0.5f, 0.5f } }, { { -0.5f, -0.5f }, { 0, 0 }, { 0.5f, 0.5f } },
		{ { -0.5f, -0.5f }, { 0.5f, -0.5f }, { -0.5f, 0.5f }, { 0.5f, 0.5f } },
		{ { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0, 0 }, { -0.5f, 0.5f }, { 0.5f, 0.5f } },
		{ { -0.5f, -0.55f }, { 0.5f, -0.55f }, { -0.5f, 0 }, { 0.5f, 0 }, { -0.5f, 0.55f }, { 0.5f, 0.55f } } };
	for(const auto& vv : vis) {
		const auto& f = caras[vv.i];
		auto P = [&](float a, float b, float sale = 1.f) { return proy(rot(f.n * sale + f.u * a + f.v * b)); };
		const float vk = clamp01(vv.z * 6.f + 0.3f);
		// bisel: la cara entera, con la luz de las esquinas redondeadas
		{
			const irr::core::vector3df vn[4] = { rot(f.n + (f.v - f.u) * 0.6f), rot(f.n + (f.u + f.v) * 0.6f), rot(f.n - (f.u + f.v) * 0.6f), rot(f.n + (f.u - f.v) * 0.6f) };
			const vector2df q[4] = { P(-1, 1, 0.94f), P(1, 1, 0.94f), P(-1, -1, 0.94f), P(1, -1, 0.94f) };
			SColor cs[4];
			for(int j = 0; j < 4; ++j)
				cs[j] = Marfil(Luz(vn[j]), 0.8f * vk);
			Quad4(tBlanco, q, cs, false);
		}
		// cara plana, un poco hacia adentro del bisel
		{
			const float e = 0.84f;
			const irr::core::vector3df vn[4] = { rot(f.n + (f.v - f.u) * 0.15f), rot(f.n + (f.u + f.v) * 0.15f), rot(f.n - (f.u + f.v) * 0.15f), rot(f.n + (f.u - f.v) * 0.15f) };
			const vector2df q[4] = { P(-e, e), P(e, e), P(-e, -e), P(e, -e) };
			SColor cs[4];
			for(int j = 0; j < 4; ++j)
				cs[j] = Marfil(Luz(vn[j]), vk);
			Quad4(tBlanco, q, cs, false);
		}
		if(vv.z < 0.12f)
			continue;
		// puntos: discos en el plano de la cara (se deforman con la perspectiva), con filo de luz y fondo hundido
		const float pr = f.val == 1 ? 0.27f : 0.17f;
		const float ka = clamp01((vv.z - 0.12f) * 4.f) * alfa;
		alfa_textura = true;
		for(int k = 0; k < f.val; ++k) {
			const float a = pips[f.val][k][0] * 0.95f, b = -pips[f.val][k][1] * 0.95f;
			const vector2df ql[4] = { P(a - pr + 0.03f, b + pr - 0.03f), P(a + pr + 0.03f, b + pr - 0.03f), P(a - pr + 0.03f, b - pr - 0.03f), P(a + pr + 0.03f, b - pr - 0.03f) };
			Quad(tDisco, ql, SColor((irr::u32)(200 * ka), 255, 255, 250), false);
			const vector2df q[4] = { P(a - pr, b + pr), P(a + pr, b + pr), P(a - pr, b - pr), P(a + pr, b - pr) };
			Quad(tDisco, q, f.val == 1 ? SColor((irr::u32)(255 * ka), 190, 22, 28) : SColor((irr::u32)(255 * ka), 28, 26, 32), false);
			const float r2 = pr * 0.55f;
			const vector2df q2[4] = { P(a - r2 - 0.04f, b + r2 + 0.04f), P(a + r2 - 0.04f, b + r2 + 0.04f), P(a - r2 - 0.04f, b - r2 + 0.04f), P(a + r2 - 0.04f, b - r2 + 0.04f) };
			Quad(tDisco, q2, f.val == 1 ? SColor((irr::u32)(160 * ka), 120, 8, 12) : SColor((irr::u32)(170 * ka), 5, 5, 8), false);
		}
		alfa_textura = false;
		// reflejo del barniz
		const float brillo = std::pow(clamp01(vv.z), 6.f) * 0.35f * alfa;
		if(brillo > 0.01f)
			Brillo(P(-0.3f, 0.35f), tam * 0.9f, escala(SColor(255, 255, 255, 255), brillo));
	}
}

void DibujarLanzamiento(float dt) {
	if(!LZ.activo)
		return;
	LZ.t += dt;
	if(LZ.t >= LZ.dur) {
		LZ.activo = false;
		return;
	}
	const auto sz = mainGame->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float t = LZ.t, vuelo = 1150.f;
	const float sal = clamp01((t - (LZ.dur - 300.f)) / 300.f);
	const int n = (int)LZ.res.size();
	for(int i = 0; i < n; ++i) {
		const float k = clamp01(t / vuelo);
		const float x = W * 0.5f + (i - (n - 1) / 2.f) * H * 0.2f;
		// sube y cae con un rebote
		float y = H * 0.5f;
		if(k < 1) {
			y -= std::sin(k * irr::core::PI) * H * 0.3f;
		} else {
			const float rb = clamp01((t - vuelo) / 260.f);
			y -= std::sin(rb * irr::core::PI) * H * 0.03f;
		}
		const float e = easeOutCubic(k);
		if(LZ.dado) {
			// se lanza desde abajo en arco, gira en 3D, rebota dos veces con su sombra y queda con el resultado de frente
			const int v = std::min(6, std::max(1, LZ.res[i]));
			float fx = 0, fy = 0;
			switch(v) {
			case 2: fy = -irr::core::PI / 2; break;
			case 5: fy = irr::core::PI / 2; break;
			case 3: fx = irr::core::PI / 2; break;
			case 4: fx = -irr::core::PI / 2; break;
			case 6: fy = irr::core::PI; break;
			default: break;
			}
			const float td = t - i * 110.f;
			const float suelo = H * 0.56f;
			const float xl = W * 0.5f + (i - (n - 1) / 2.f) * H * 0.2f;
			const float x0 = xl - H * 0.38f + i * H * 0.08f;
			const float T1 = 820.f, T2 = 1130.f, T3 = 1330.f;
			float hy = 0, px = xl;
			if(td < T1) {
				// sale desde fuera de la pantalla por abajo, sube en arco y cae
				const float u = clamp01(td / T1);
				px = x0 + (xl - x0) * easeOutCubic(u);
				hy = (suelo - H * 1.12f) * (1 - u) + H * 0.62f * 4 * u * (1 - u);
			} else if(td < T2)
				hy = H * 0.085f * std::sin((td - T1) / (T2 - T1) * irr::core::PI);
			else if(td < T3)
				hy = H * 0.025f * std::sin((td - T2) / (T3 - T2) * irr::core::PI);
			const float s = clamp01(td / T3);
			const float giro = std::pow(1 - s, 2.2f);
			const float ax = fx + giro * irr::core::PI * (6.f + 2 * i), ay = fy + giro * irr::core::PI * (8.f - 2 * i), az = giro * irr::core::PI * 3.f;
			const float tam = H * 0.058f * (1 + 0.35f * std::max(0.f, hy) / (H * 0.4f)) * (1 - sal);
			const float cy = suelo - hy - tam * 1.05f;
			if(td > 0) {
				// sombra en el tablero: mas chica y suave cuanto mas alto
				const float hk = clamp01(hy / (H * 0.35f));
				const float sa = clamp01(td / (T1 * 0.5f) - 0.6f);
				const vector2df sc(px + std::max(0.f, hy) * 0.12f, suelo - tam * 0.05f);
				const float sw = tam * (1.5f - 0.6f * hk), sh = sw * 0.32f;
				alfa_textura = true;
				const vector2df qs[4] = { { sc.X - sw, sc.Y - sh }, { sc.X + sw, sc.Y - sh }, { sc.X - sw, sc.Y + sh }, { sc.X + sw, sc.Y + sh } };
				Quad(tDisco, qs, SColor((irr::u32)(150 * sa * (1 - 0.7f * hk) * (1 - sal)), 0, 0, 0), false);
				alfa_textura = false;
				// polvo de luz al tocar el tablero
				for(float imp : { T1, T2, T3 }) {
					const float ki = (td - imp) / 260.f;
					if(ki > 0 && ki < 1) {
						const float rr = tam * (0.8f + 1.6f * ki);
						const vector2df qa[4] = { { px - rr, suelo - rr * 0.3f }, { px + rr, suelo - rr * 0.3f }, { px - rr, suelo + rr * 0.3f }, { px + rr, suelo + rr * 0.3f } };
						Quad(tAro, qa, escala(SColor(255, 255, 220, 150), (1 - ki) * (imp == T1 ? 0.7f : 0.4f)), true);
					}
				}
				// al quedar quieto: brillo dorado detras del dado
				if(td > T3)
					Brillo(vector2df(px, cy), tam * 4.f, escala(SColor(255, 255, 200, 80), (0.35f + 0.15f * std::sin(t / 120.f)) * clamp01((td - T3) / 200.f) * (1 - sal)));
				Cubo(vector2df(px, cy), tam, ax, ay, az, 1.f - sal);
			}
		} else {
			// moneda: gira sobre su eje (se aplasta) y cae mostrando el resultado
			const bool cara = LZ.res[i] != 0;
			const float giro = (1 - e) * irr::core::PI * 14.f;
			const float sx = std::cos(giro);
			const bool frente = (sx >= 0) == cara;
			const float r = H * 0.075f * (1 - sal);
			const vector2df q[4] = { { x - r * std::fabs(sx), y - r }, { x + r * std::fabs(sx), y - r }, { x - r * std::fabs(sx), y + r }, { x + r * std::fabs(sx), y + r } };
			alfa_textura = true;
			Quad(tDisco, q, SColor(255, 150, 105, 20), false);
			vector2df q2[4];
			for(int j = 0; j < 4; ++j)
				q2[j] = vector2df(x, y) + (q[j] - vector2df(x, y)) * 0.86f;
			Quad(tDisco, q2, frente ? SColor(255, 250, 200, 60) : SColor(255, 215, 160, 40), false);
			alfa_textura = false;
			Brillo(vector2df(x, y), r * 2.4f, escala(SColor(255, 255, 210, 90), 0.3f));
			if(fNom && std::fabs(sx) > 0.35f) {
				const std::wstring s = std::wstring(gDataManager->GetSysString(frente ? 60 : 61));
				const int w = AnchoTexto(fNom, s);
				fNom->drawustring(irr::core::ustring(s.c_str()), irr::core::recti((int)(x - w / 2.f), (int)(y - r * 0.4f), (int)(x + w / 2.f + 2), (int)(y + r * 0.4f)), SColor(255, 90, 55, 5), false, true);
			}
		}
		// resultado escrito debajo al terminar
		if(t > (LZ.dado ? 1350.f + i * 110.f : vuelo) && fLP) {
			const std::wstring s = LZ.dado ? std::to_wstring(LZ.res[i]) : std::wstring(gDataManager->GetSysString(LZ.res[i] ? 60 : 61));
			const int w = AnchoTexto(fLP, s);
			const float al = clamp01((t - vuelo) / 200.f) * (1 - sal);
			Texto(fLP, s, irr::core::recti((int)(x - w / 2.f), (int)(H * 0.62f), (int)(x + w / 2.f + 4), (int)(H * 0.72f)), SColor((irr::u32)(255 * al), 255, 215, 80));
		}
	}
}

// ---------------------------------------------------------------------------
// flecha de ataque amarilla
// flecha de ataque curva en 3D: sale del atacante, sube en arco y baja sobre el objetivo
void Flecha3D(irr::core::vector3df a, irr::core::vector3df b, float k, float alfa) {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	irr::core::vector3df dd = b - a;
	dd.Z = 0;
	const float alto = 0.7f + dd.getLength() * 0.3f;
	const float umax = easeOutCubic(clamp01(k));
	if(umax < 0.03f || alfa <= 0)
		return;
	const int N = 30;
	std::vector<vector2df> pts;
	for(int i = 0; i <= N; ++i) {
		const float u = umax * i / N;
		irr::core::vector3df p = a + (b - a) * u;
		p.Z += alto * 4 * u * (1 - u);
		pts.push_back(Pantalla(p));
	}
	const float w = H * 0.0105f, cab = H * 0.048f;
	vector2df dir = pts.back() - pts[N - 2];
	if(dir.getLength() < 0.01f)
		return;
	dir.normalize();
	const vector2df pt = pts.back(), base = pt - dir * cab;
	auto Cuerpo = [&](float ancho, SColor col, bool sumar) {
		const SColor cs4[4] = { col, col, col, col };
		for(int i = 0; i < N; ++i) {
			vector2df p0 = pts[i], p1 = pts[i + 1];
			if(i == N - 1)
				p1 = base;
			vector2df t = p1 - p0;
			const float l = t.getLength();
			if(l < 0.3f)
				continue;
			t /= l;
			const vector2df n(-t.Y, t.X);
			const float g = ancho * (0.75f + 0.45f * std::sin(irr::core::PI * (float)i / N));
			const vector2df q[4] = { p0 + n * g - t * g * 0.5f, p1 + n * g + t * g * 0.5f, p0 - n * g - t * g * 0.5f, p1 - n * g + t * g * 0.5f };
			Quad4(tBlanco, q, cs4, sumar);
		}
	};
	auto Punta = [&](float esc, SColor col, bool sumar) {
		const vector2df n(-dir.Y, dir.X);
		const vector2df b2 = pt - dir * cab * esc;
		const vector2df q[4] = { b2 + n * cab * 0.72f * esc, pt + dir * (esc - 1) * cab * 0.3f, b2 - n * cab * 0.72f * esc, pt + dir * (esc - 1) * cab * 0.3f };
		const SColor cs4[4] = { col, col, col, col };
		Quad4(tBlanco, q, cs4, sumar);
	};
	Cuerpo(w * 1.7f, SColor((irr::u32)(150 * alfa), 10, 6, 0), false);
	Punta(1.3f, SColor((irr::u32)(170 * alfa), 10, 6, 0), false);
	Cuerpo(w, SColor((irr::u32)(255 * alfa), 255, 196, 40), false);
	Punta(1.f, SColor((irr::u32)(255 * alfa), 255, 200, 45), false);
	Cuerpo(w * 0.32f, escala(SColor(255, 255, 250, 205), alfa), true);
	// destellos que corren por la flecha hacia la punta
	for(int i = 0; i < 4; ++i) {
		const float f = std::fmod(reloj / 480.f + i / 4.f, 1.f);
		const vector2df pc = pts[std::min(N, (int)(f * N))];
		Brillo(pc, w * 5.f, escala(SColor(255, 255, 232, 130), alfa * std::sin(f * irr::core::PI)));
	}
	Brillo(pt, cab * 2.2f, escala(SColor(255, 255, 190, 40), 0.55f * alfa));
}

void Explosion(vector2df p, float tam, float retraso) {
	// fuego que sube, chispas y onda
	for(int k = 0; k < 18; ++k) {
		Particula pt{};
		pt.pos = p + vector2df(azar(-tam, tam) * 0.25f, azar(-tam, tam) * 0.15f);
		const float ang = azar(-irr::core::PI, 0), v = azar(0.15f, 0.7f) * tam / 160.f;
		pt.vel = vector2df(std::cos(ang) * v, std::sin(ang) * v);
		pt.vida = pt.vida_max = azar(450, 900) + retraso;
		pt.tam = tam * azar(0.12f, 0.3f);
		pt.gravedad = -0.0004f * tam / 160.f;
		const int tono = (int)azar(0, 3);
		pt.color = tono == 0 ? SColor(255, 255, 120, 30) : (tono == 1 ? SColor(255, 255, 190, 60) : SColor(255, 255, 70, 20));
		pt.raya = k % 3 == 0;
		E.particulas.push_back(pt);
	}
}
struct ExplosionPend { irr::core::vector3df pos; float tam, falta; };
std::vector<ExplosionPend> explosiones_pend;
void AvanzarExplosiones(float dt) {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	for(auto it = explosiones_pend.begin(); it != explosiones_pend.end();) {
		it->falta -= dt;
		if(it->falta > 0) {
			++it;
			continue;
		}
		Explosion(Pantalla(it->pos), H * it->tam, 0);
		Efecto(FX_DESTELLO, it->pos, 420, SColor(255, 255, 170, 60));
		Efecto(FX_ARO, it->pos, 520, SColor(255, 255, 120, 30));
		it = explosiones_pend.erase(it);
	}
}
} // namespace

// ============================================================================
// Carta destruida: brilla, se quema de abajo hacia arriba (la linea de fuego sube, cuelga una gota
// fundida y los pedazos se desprenden como cenizas) y una bola de fuego vuela en curva al cementerio.
// ============================================================================
constexpr int QNX = 7, QNY = 10;
constexpr float Q_ARDE = 860.f, Q_VUELO = 560.f;
float QuemaTotal() { return Q_ARDE + Q_VUELO - 60.f; }
struct Quema {
	irr::video::ITexture* tex = nullptr;
	vector2df q[4];
	float t = 0, alto = 0;
	bool invertida = false, aterrizo = false;
	irr::core::vector3df desde, hasta;
	float ruido[QNX * QNY];
	bool ardida[QNX * QNY];
	vector2df rastro[12];
	int nr = 0;
	float rt = 0;
};
std::vector<Quema> quemas;
struct Ceniza { irr::video::ITexture* tex; vector2df c[4]; vector2df centro, vel; float vang, t, vida; irr::core::rectf uv; };
std::vector<Ceniza> cenizas;

void Quemar(ClientCard* pcard, bool cara, irr::core::vector3df desde, irr::core::vector3df hasta) {
	if(AnimOff() || !pcard)
		return;
	Quema Q{};
	if(!EsquinasCampo(pcard, Q.q))
		for(auto& v : Q.q)
			v = Pantalla(desde);
	Q.tex = (cara && pcard->code) ? mainGame->imageManager.GetTextureCard(pcard->code, imgType::ART) : mainGame->imageManager.tCover[pcard->controler & 1];
	Q.alto = std::fabs(Q.q[2].Y - Q.q[0].Y) + 1;
	Q.invertida = Q.q[2].Y < Q.q[0].Y;
	Q.desde = desde;
	Q.hasta = hasta;
	for(int k = 0; k < QNX * QNY; ++k) {
		Q.ruido[k] = azar(0, 1);
		Q.ardida[k] = false;
	}
	quemas.push_back(Q);
}

void Chispa(vector2df p, float alto, bool sube) {
	Particula pt{};
	pt.pos = p;
	pt.vel = vector2df(azar(-0.06f, 0.06f), sube ? azar(-0.22f, -0.08f) : azar(-0.05f, 0.05f)) * (alto / 160.f);
	pt.vida = pt.vida_max = azar(350, 750);
	pt.tam = alto * azar(0.03f, 0.07f);
	pt.gravedad = -0.0002f * alto / 160.f;
	pt.color = azar(0, 1) < 0.5f ? SColor(255, 255, 150, 40) : SColor(255, 255, 215, 120);
	pt.raya = false;
	E.particulas.push_back(pt);
}

void DibujarCenizas(float dt) {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	const float g = H * 0.0000011f;
	for(auto it = cenizas.begin(); it != cenizas.end();) {
		auto& z = *it;
		z.t += dt;
		if(z.t >= z.vida) {
			it = cenizas.erase(it);
			continue;
		}
		const float k = z.t / z.vida;
		const vector2df d = z.vel * z.t + vector2df(0, 0.5f * g * z.t * z.t);
		const float ang = z.vang * z.t, cs = std::cos(ang), sn = std::sin(ang), es = 1 - 0.55f * k;
		vector2df c[4];
		for(int i = 0; i < 4; ++i) {
			const vector2df l = (z.c[i] - z.centro) * es;
			c[i] = z.centro + d + vector2df(l.X * cs - l.Y * sn, l.X * sn + l.Y * cs);
		}
		const float brasa = clamp01(1 - z.t / 260.f);
		const irr::u32 gris = (irr::u32)(255 - 200 * clamp01(z.t / 300.f));
		const SColor col((irr::u32)(255 * (1 - k)), gris, (irr::u32)(gris * 0.8f), (irr::u32)(gris * 0.7f));
		const SColor cs4[4] = { col, col, col, col };
		if(z.tex)
			Quad4(z.tex, c, cs4, false, z.uv);
		if(brasa > 0) {
			const SColor b = escala(SColor(255, 255, 130, 30), brasa);
			const SColor bs[4] = { b, b, b, b };
			Quad4(tBlanco, c, bs, true);
		}
		++it;
	}
}

void DibujarQuemas(float dt) {
	DibujarCenizas(dt);
	const float H = (float)mainGame->driver->getScreenSize().Height;
	for(auto it = quemas.begin(); it != quemas.end();) {
		auto& Q = *it;
		Q.t += dt;
		const float t = Q.t;
		if(t > QuemaTotal() + 300) {
			it = quemas.erase(it);
			continue;
		}
		// tamano minimo del fuego para que se vea aun en cartas lejanas
		const float AL = std::max(Q.alto, H * 0.14f);
		const float W = std::max((Q.q[1] - Q.q[0]).getLength() + 1, AL * 0.7f);
		if(t < Q_ARDE + 40) {
			// frente del fuego en altura de pantalla: 1 = abajo, 0 = arriba
			const float f = 1.06f - 1.14f * clamp01((t - 260.f) / (Q_ARDE - 260.f));
			const float blanco = t < 200 ? clamp01(t / 120.f) : 1 - clamp01((t - 200.f) / 220.f);
			if(blanco > 0) {
				const vector2df m = Centro(Q.q);
				vector2df o[4];
				for(int k = 0; k < 4; ++k)
					o[k] = m + (Q.q[k] - m) * 1.18f;
				Quad(tAura, o, escala(SColor(255, 255, 250, 240), 0.8f * blanco), true);
			}
			for(int j = 0; j < QNY; ++j)
				for(int i = 0; i < QNX; ++i) {
					const int k = j * QNX + i;
					if(Q.ardida[k])
						continue;
					const float u0 = (float)i / QNX, u1 = (float)(i + 1) / QNX, v0 = (float)j / QNY, v1 = (float)(j + 1) / QNY;
					const float vm = (v0 + v1) / 2;
					const float vs = Q.invertida ? 1 - vm : vm;
					const float umbral = vs + (Q.ruido[k] - 0.5f) * 0.12f;
					vector2df c[4] = { Bilineal(Q.q, u0, v0), Bilineal(Q.q, u1, v0), Bilineal(Q.q, u0, v1), Bilineal(Q.q, u1, v1) };
					if(umbral > f) {
						Q.ardida[k] = true;
						Ceniza z{};
						z.tex = Q.tex;
						for(int n = 0; n < 4; ++n)
							z.c[n] = c[n];
						z.centro = Centro(c);
						z.vel = vector2df(azar(-0.1f, 0.1f) + (u0 - 0.5f) * 0.12f, azar(-0.04f, 0.12f)) * (Q.alto / 160.f);
						z.vang = azar(-0.008f, 0.008f);
						z.t = 0;
						z.vida = azar(650, 1150);
						z.uv = irr::core::rectf(u0, v0, u1, v1);
						cenizas.push_back(z);
						if(azar(0, 1) < 0.8f)
							Chispa(z.centro, AL, true);
						continue;
					}
					const SColor bl(255, 255, 255, 255);
					const SColor bls[4] = { bl, bl, bl, bl };
					if(Q.tex)
						Quad4(Q.tex, c, bls, false, irr::core::rectf(u0, v0, u1, v1));
					const float dist = f - umbral;
					if(dist < 0.16f) {
						const float b = 1 - dist / 0.16f;
						const SColor os((irr::u32)(170 * b), 35, 12, 0);
						const SColor oss[4] = { os, os, os, os };
						Quad4(tBlanco, c, oss, false);
						const SColor gl = escala(SColor(255, 255, 120, 30), b);
						const SColor gls[4] = { gl, gl, gl, gl };
						Quad4(tBlanco, c, gls, true);
					}
					if(blanco > 0) {
						const SColor wb = escala(SColor(255, 255, 255, 255), 0.35f * blanco);
						const SColor wbs[4] = { wb, wb, wb, wb };
						Quad4(tBlanco, c, wbs, true);
					}
				}
			// linea de fuego que sube, con la gota fundida colgando
			if(t > 260 && f > -0.04f && f < 1.04f) {
				const vector2df pe = Bilineal(Q.q, 0.5f, clamp01(Q.invertida ? 1 - f : f));
				QuadRotado(tBrillo, pe, W * 1.5f, AL * 0.14f, 0, escala(SColor(255, 255, 205, 225), 1.f), true);
				Brillo(pe + vector2df(0, AL * 0.08f), W * 1.2f, escala(SColor(255, 255, 110, 20), 1.f));
				Brillo(pe + vector2df(0, AL * 0.16f), W * 0.75f, escala(SColor(255, 255, 160, 50), 0.9f));
				for(int n = 0; n < 3; ++n)
					Chispa(pe + vector2df(azar(-0.5f, 0.5f) * W, 0), AL, true);
			}
		}
		// bola de fuego que vuela en curva al cementerio
		const float tv0 = Q_ARDE - 60.f;
		if(t >= tv0 && !Q.aterrizo) {
			const float k = clamp01((t - tv0) / Q_VUELO);
			const float e = k * k * (3 - 2 * k);
			irr::core::vector3df p = Q.desde + (Q.hasta - Q.desde) * e;
			p.Z += 0.25f * (1 - k) + 2.1f * std::sin(irr::core::PI * k);
			const vector2df ps = Pantalla(p);
			Q.rt += dt;
			if(Q.rt > 16) {
				Q.rt = 0;
				for(int n = 11; n > 0; --n)
					Q.rastro[n] = Q.rastro[n - 1];
				Q.rastro[0] = ps;
				Q.nr = std::min(Q.nr + 1, 12);
			}
			const float aparece = clamp01((t - tv0) / 120.f);
			for(int n = 1; n < Q.nr; ++n)
				Brillo(Q.rastro[n], H * (0.075f - n * 0.005f), escala(SColor(255, 255, 110, 20), aparece * (0.55f - n * 0.04f)));
			Brillo(ps, H * 0.15f, escala(SColor(255, 255, 110, 20), 0.7f * aparece));
			Brillo(ps, H * 0.075f, escala(SColor(255, 255, 215, 120), 0.95f * aparece));
			Brillo(ps, H * 0.032f, escala(SColor(255, 255, 255, 240), aparece));
			for(int n = 0; n < 3; ++n) // lenguas de fuego que tiemblan
				Brillo(ps + vector2df(azar(-1, 1) * H * 0.015f, -azar(0, 1) * H * 0.03f), H * 0.045f, escala(SColor(255, 255, 150, 40), 0.6f * aparece));
			Chispa(ps, H * 0.25f, true);
			if(k >= 1) {
				Q.aterrizo = true;
				Explosion(Pantalla(Q.hasta), H * 0.11f, 0);
				Efecto(FX_ARO, Q.hasta, 600, SColor(255, 255, 130, 30));
				Efecto(FX_DESTELLO, Q.hasta, 420, SColor(255, 255, 200, 90));
			}
		}
		++it;
	}
}


// ---- llamadas publicas

bool DibujarAtributo(uint32_t tipo, uint32_t attr, float cx, float cy, float tam, float a) {
	Texturas2();
	if(!tAtrib)
		return false;
	int i = -1;
	if(tipo & TYPE_SPELL) i = 7;
	else if(tipo & TYPE_TRAP) i = 8;
	else if(attr & ATTRIBUTE_WIND) i = 0;
	else if(attr & ATTRIBUTE_WATER) i = 1;
	else if(attr & ATTRIBUTE_EARTH) i = 2;
	else if(attr & ATTRIBUTE_FIRE) i = 3;
	else if(attr & ATTRIBUTE_DARK) i = 4;
	else if(attr & ATTRIBUTE_LIGHT) i = 5;
	else if(attr & ATTRIBUTE_DIVINE) i = 6;
	if(i < 0)
		return false;
	Celda(tAtrib, 3, 3, i, cx, cy, tam, SColor((irr::u32)(255 * a), 255, 255, 255));
	return true;
}

bool DibujarCara(int jugador, float cx, float cy, float tam) {
	Texturas2();
	if(!tCaras || jugador < 0 || jugador > 1)
		return false;
	if(caras_jugador[jugador] < 0) {
		// al azar, distinta para cada jugador
		do
			caras_jugador[jugador] = (int)azar(0, NUM_CARAS - 0.01f);
		while(caras_jugador[jugador] == caras_jugador[1 - jugador]);
	}
	Celda(tCaras, 8, 4, caras_jugador[jugador], cx, cy, tam, SColor(255, 255, 255, 255));
	return true;
}

void RomperCarta(ClientCard* pcard, bool boca_arriba) {
	CrearRotura({ pcard, pcard->code, boca_arriba && pcard->code != 0, (int)pcard->controler });
}

int Negar(ClientCard* pcard) {
	if(AnimOff() || !pcard)
		return 0;
	rayos.push_back({ pcard, 0, 1400 });
	return AFrames(1400);
}

int Objetivo(ClientCard* pcard) {
	if(AnimOff() || !pcard)
		return 0;
	parpadeos.push_back({ pcard, 0, 720 });
	return AFrames(720);
}

int Barajar(int jugador) {
	if(AnimOff())
		return 0;
	auto& mazo = mainGame->dField.deck[jugador & 1];
	if(mazo.size() < 2)
		return 0;
	if(BJ.activo)
		TerminarBarajeo();
	BJ = Barajeo{};
	BJ.activo = true;
	BJ.jugador = jugador;
	BJ.M = mazo.back()->mTransform;
	BJ.paso = std::max(0.004f, (mazo.back()->curPos.Z - mazo.front()->curPos.Z) / 13.f);
	BJ.dur = 1500;
	for(auto c : mazo) {
		BJ.cartas.push_back(c);
		ocultas[c] = 1;
	}
	return AFrames(BJ.dur);
}

int Revelar(uint32_t code) {
	if(AnimOff() || !code)
		return 0;
	RV = Revela{};
	RV.activo = true;
	RV.code = code;
	RV.dur = 1250;
	return AFrames(RV.dur);
}

void Fase(uint16_t fase) {
	fase_actual = fase;
}

int Lanzar(bool dado, const std::vector<int>& res) {
	if(AnimOff() || res.empty())
		return 0;
	LZ = Lanzamiento{};
	LZ.activo = true;
	LZ.dado = dado;
	LZ.res = res;
	LZ.dur = dado ? 2500.f : 2100.f;
	return AFrames(LZ.dur);
}

void DibujarExtrasCampo(float dt) {
	Texturas2();
	DibujarPersistentes();
	DibujarQuemas(dt);
	DibujarParpadeos(dt);
	DibujarRayos(dt);
	DibujarRoturas(dt);
	DibujarBarajeo(dt);
	AvanzarExplosiones(dt);
}

void DemoTick(float dt);
void DibujarExtras2D(float dt) {
	DibujarRevela(dt);
	DibujarLanzamiento(dt);
	DemoTick(dt);
}

void ReiniciarExtras() {
	ReiniciarPrincipios();
	caras_jugador[0] = caras_jugador[1] = -1;
	roturas.clear();
	roturas_pend.clear();
	rayos.clear();
	parpadeos.clear();
	TerminarBarajeo();
	ocultas.clear();
	quemas.clear();
	cenizas.clear();
	RV.activo = false;
	LZ.activo = false;
	fase_actual = 0;
}

bool ClicFases(const irr::SEvent& ev) {
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	const int i = DiscoBajo(p);
	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(i < 0 || !FaseUsable(i))
			return false;
		fase_apretada = i;
		return true;
	case irr::EMIE_LMOUSE_LEFT_UP: {
		if(fase_apretada < 0)
			return false;
		const int a = fase_apretada;
		fase_apretada = -1;
		if(a == i && FaseUsable(a)) {
			irr::SEvent e{};
			e.EventType = irr::EET_GUI_EVENT;
			e.GUIEvent.Caller = discos[a].boton;
			e.GUIEvent.Element = nullptr;
			e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
			mainGame->device->postEventFromUser(e);
		}
		return true;
	}
	default:
		return false;
	}
}

// flecha y explosiones del ataque (las llama el ataque)
void FlechaAtaque(irr::core::vector3df desde, irr::core::vector3df hasta, float k, float alfa) {
	Flecha3D(desde, hasta, k, alfa);
}

void ExplosionEn(irr::core::vector3df pos, float tam_rel, float retraso) {
	explosiones_pend.push_back({ pos, tam_rel, retraso });
}

// ============================================================================
// Modo demostracion (FINO_DEMO=1): en una repeticion, cuando hay monstruos de los dos lados,
// pausa y ejecuta cada animacion una por una con su nombre arriba; al final sigue la repeticion.
// ============================================================================
namespace {
struct PasoDemo { const wchar_t* nombre; float dur; };
const PasoDemo PASOS[] = {
	{ L"FASES", 3400 }, { L"ROBAR CARTA", 1500 }, { L"OBJETIVO", 1400 }, { L"ACTIVACIÓN", 1300 }, { L"CADENA", 2100 },
	{ L"RESOLVER", 1800 }, { L"NEGACIÓN", 1600 }, { L"COLOCAR BOCA ABAJO", 2600 }, { L"VOLTEO", 1400 },
	{ L"EQUIPO", 2600 }, { L"TOMAR CONTROL", 2800 }, { L"MATERIALES XYZ", 1500 }, { L"INVOCACIÓN XYZ", 2600 },
	{ L"DESACOPLAR MATERIAL", 1600 }, { L"DESTRUCCIÓN: SE QUEMA", 2000 }, { L"ATAQUE", 2000 }, { L"ATAQUE CON +3000 ATK  (SONIDO RARO 1/100)", 2400 },
	{ L"ATAQUE DIRECTO", 2400 }, { L"BARAJAR", 1400 }, { L"REVELAR CARTA", 1700 }, { L"MONEDA 3D", 2500 }, { L"DADO 3D", 3000 }, { L"MÚSICA: BOTÓN Y VOLUMEN", 4200 },
	{ L"RESPLANDOR AZUL Y CASILLA DORADA", 3600 }, { L"MENÚ DE LA CARTA", 3000 }, { L"PREGUNTA SÍ / NO", 3000 }, { L"VER CARTAS EN 3D", 3500 } };
constexpr int NPASOS = (int)(sizeof(PASOS) / sizeof(PASOS[0]));

struct EstadoDemo {
	bool hecho = false, activo = false;
	int paso = -1;
	float t = 0, espera = 0;
	ClientCard *m0 = nullptr, *m1 = nullptr, *m2 = nullptr, *r0 = nullptr, *r1 = nullptr;
	uint8_t pos_m1 = 0;
	int32_t atk = 0;
	uint16_t fase = 0;
	int vol = 100;
	uint32_t msg = 0;
} D;

ClientCard* MonDemo(int p, int k) {
	int n = 0;
	for(auto c : mainGame->dField.mzone[p])
		if(c && (c->position & POS_FACEUP) && c->code) {
			if(n == k)
				return c;
			++n;
		}
	return nullptr;
}

void PulsarBoton(irr::gui::IGUIButton* b) {
	irr::SEvent e{};
	e.EventType = irr::EET_GUI_EVENT;
	e.GUIEvent.Caller = b;
	e.GUIEvent.Element = nullptr;
	e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
	mainGame->device->postEventFromUser(e);
}

// mueve la carta a un punto cualquiera (no a su zona) con arco y efecto de llegada
void MoverDemo(ClientCard* c, irr::core::vector3df dest, float giroZ, int frames, int tipo, float alto) {
	const float ms = frames * 1000.f / 60.f;
	c->dPos = (dest - c->curPos) / ms;
	c->dRot = irr::core::vector3df(0, 0, giroZ / ms);
	c->is_moving = true;
	c->aniFrame = ms;
	Registrar(c, tipo, frames, alto);
}

void IniciarPaso(int i) {
	auto& d = D;
	if(i == 1) { // robar: la ultima carta de la mano vuelve a salir del mazo
		auto& mano = mainGame->dField.hand[0];
		auto& mazo = mainGame->dField.deck[0];
		if(!mano.empty() && !mazo.empty()) {
			auto c = mano.back();
			c->curPos = mazo.back()->curPos + irr::core::vector3df(0, 0, 0.02f);
			c->curRot = mazo.back()->curRot;
			Robar(c, true);
		}
		return;
	}
	if(i > 1)
		--i;
	switch(i) {
	case 0: d.fase = fase_actual; break;
	case 1: Objetivo(d.r0); Objetivo(d.r1); break;
	case 2: Activar(d.m0, d.m0->code, 1); break;
	case 3: Activar(d.r0, d.r0->code, 2); break;
	case 4:
		B = Letrero{};
		B.activo = true;
		B.resolver = true;
		B.numero = 2;
		B.dur = 1250;
		B.codigos = { d.m0->code, d.r0->code };
		K = Carga{};
		K.carta = d.r0;
		K.dur = 600;
		K.col = SColor(255, 255, 210, 110);
		break;
	case 5: Negar(d.r0); break;
	case 6:
		d.pos_m1 = d.m1->position;
		d.m1->position = POS_FACEDOWN_DEFENSE;
		mainGame->dField.MoveCard(d.m1, 18);
		Registrar(d.m1, V_COLOCAR, 18, 0.9f);
		Sonido("colocar_monstruo");
		break;
	case 7:
		d.m1->position = d.pos_m1;
		Voltear(d.m1, POS_FACEDOWN_DEFENSE, d.pos_m1);
		if(!SonidoMomento("inv_volteo"))
			Sonido("invocar");
		break;
	case 8: d.m1->equipTarget = d.m0; break;
	case 9:
		d.m1->equipTarget = nullptr;
		MoverDemo(d.r1, irr::core::vector3df(d.r1->curPos.X, std::fabs(d.r1->curPos.Y) + 0.2f, d.r1->curPos.Z), irr::core::PI, 34, V_CONTROL, 3.f);
		break;
	case 10:
		MoverDemo(d.m1, d.m0->curPos + irr::core::vector3df(0.06f, -0.06f, -0.004f), 0, 20, V_MATERIAL, 1.2f);
		if(d.m2)
			MoverDemo(d.m2, d.m0->curPos + irr::core::vector3df(-0.06f, 0.06f, -0.008f), 0, 24, V_MATERIAL, 1.2f);
		break;
	case 11:
		if(StartSummon(d.m0, d.m0->code, Summon::SPECIAL)) {
			E.extra = true;
			E.grande = true;
		}
		if(!SonidoInvocar(d.m0->code, "inv_especial", false))
			Sonido("invocar");
		break;
	case 12:
		Efecto(FX_DESTELLO, d.m1->curPos, 380, SColor(255, 190, 110, 255));
		mainGame->dField.MoveCard(d.m1, 24);
		Registrar(d.m1, V_CEMENTERIO, 24, 1.5f);
		if(d.m2) {
			mainGame->dField.MoveCard(d.m2, 28);
			Registrar(d.m2, V_CEMENTERIO, 28, 1.5f);
		}
		break;
	case 13: {
		// una carta de tu lado (mas cerca de la camara) se quema y el fuego va a tu cementerio
		ClientCard* qc = d.m2 ? d.m2 : d.m1;
		irr::core::vector3df cem = qc->curPos + irr::core::vector3df(3.f, 0, 0);
		if(!mainGame->dField.grave[0].empty())
			cem = mainGame->dField.grave[0].back()->curPos;
		ocultas[qc] = 2;
		for(auto o : qc->overlayed)
			ocultas[o] = 2;
		Quemar(qc, true, qc->curPos, cem);
		Sonido("sale_campo");
		break;
	}
	case 14: StartAttack(d.m0, d.r1, 0, 0); break;
	case 15:
		d.atk = d.m1->attack;
		d.m1->attack = 3500;
		StartAttack(d.m1, d.r1, 0, 0);
		break;
	case 16: d.m1->attack = d.atk; StartAttack(d.m0, nullptr, 0, 0); break;
	case 17: Barajar(0); break;
	case 18: Revelar(d.r1->code); break;
	case 19: Lanzar(false, { 1, 0, 1 }); break;
	case 20: Lanzar(true, { 6, 3 }); break;
	case 21: musica_abierta = true; d.vol = gGameConfig->musicVolume; break;
	case 22: {
		// cartas que se pueden escoger (azul), una escogida, casillas libres para colocar y la casilla bajo el raton
		auto& f = mainGame->dField;
		for(auto c : f.hand[0])
			c->is_selectable = true;
		d.m0->is_selectable = true;
		if(d.m1) {
			d.m1->is_selectable = true;
			d.m1->is_selected = true;
		}
		d.msg = mainGame->dInfo.curMsg;
		mainGame->dInfo.curMsg = MSG_SELECT_PLACE;
		f.selectable_field = 0;
		int libre = -1;
		for(int k = 0; k < 5; ++k)
			if(!f.mzone[0][k]) {
				if(libre < 0)
					libre = k;
				else
					f.selectable_field |= 1u << k;
			}
		if(libre >= 0) {
			f.hovered_location = LOCATION_MZONE;
			f.hovered_controler = 0;
			f.hovered_sequence = (uint8_t)libre;
		}
		break;
	}
	case 23: {
		auto g = mainGame;
		for(auto b : { g->btnActivate, g->btnSummon, g->btnSPSummon, g->btnMSet, g->btnSSet, g->btnRepos, g->btnAttack, g->btnShowList, g->btnOperation, g->btnReset })
			b->setVisible(false);
		g->btnActivate->setVisible(true);
		g->btnSummon->setVisible(true);
		g->btnMSet->setVisible(true);
		const auto pc = Pantalla(d.m0->curPos);
		const irr::s32 w = g->Scale(100), h = g->Scale(70);
		g->wCmdMenu->setRelativePosition(irr::core::recti((irr::s32)pc.X - w / 2, (irr::s32)pc.Y - h - g->Scale(30), (irr::s32)pc.X + w / 2, (irr::s32)pc.Y - g->Scale(30)));
		g->wCmdMenu->setVisible(true);
		break;
	}
	case 24: {
		auto g = mainGame;
		g->stQMessage->setText(L"¿Quieres activar una carta en cadena?");
		g->wQuery->setVisible(true);
		break;
	}
	case 25:
		mainGame->dField.ShowPileDisplayCards(LOCATION_DECK, 0);
		break;
	default: break;
	}
}

void DuranteDemo(int i, float t, float t0) {
	auto& d = D;
	if(i == 1)
		return;
	if(i > 1)
		--i;
	auto Cruza = [&](float ms) { return t0 < ms && t >= ms; };
	switch(i) {
	case 0: {
		static const uint16_t fs[6] = { PHASE_DRAW, PHASE_STANDBY, PHASE_MAIN1, PHASE_BATTLE, PHASE_MAIN2, PHASE_END };
		fase_actual = fs[std::min(5, (int)(t / 520.f))];
		break;
	}
	case 9:
		if(Cruza(1800.f))
			mainGame->dField.MoveCard(d.r1, 22);
		break;
	case 15:
		if(Cruza(700.f))
			Sonido("raro");
		break;
	case 16:
		if(Cruza(650.f))
			Sonido("baja_vida");
		break;
	case 21: {
		// baja el volumen hasta 10 y lo vuelve a subir, para que se oiga el cambio
		const float k = clamp01((t - 600.f) / 3000.f);
		const float f = k < 0.5f ? 1 - 1.8f * k : 0.1f + 1.8f * (k - 0.5f);
		AplicarVolumen((int)(d.vol * std::max(0.1f, std::min(1.f, f))));
		break;
	}
	default: break;
	}
}

void TerminarPaso(int i) {
	auto& d = D;
	if(i == 1)
		return;
	if(i > 1)
		--i;
	if(i == 0)
		fase_actual = d.fase;
	if(i == 21) {
		AplicarVolumen(d.vol);
		musica_abierta = false;
	}
	if(i == 22) {
		auto& f = mainGame->dField;
		for(auto c : f.hand[0])
			c->is_selectable = false;
		d.m0->is_selectable = false;
		if(d.m1)
			d.m1->is_selectable = d.m1->is_selected = false;
		f.selectable_field = 0;
		f.hovered_location = 0;
		mainGame->dInfo.curMsg = d.msg;
	}
	if(i == 23)
		mainGame->wCmdMenu->setVisible(false);
	if(i == 24)
		mainGame->wQuery->setVisible(false);
	if(i == 25)
		mainGame->wCardDisplay->setVisible(false);
	if(i == 13) {
		for(auto it = ocultas.begin(); it != ocultas.end();)
			it = it->second == 2 ? ocultas.erase(it) : std::next(it);
	}
}
} // namespace

void DemoTick(float dt) {
	auto& d = D;
	if(d.hecho || !mainGame->dInfo.isInDuel || !mainGame->dInfo.isReplay || !_wgetenv(L"FINO_DEMO"))
		return;
	if(!d.activo) {
		if(!MonDemo(0, 1) || !MonDemo(1, 1) || E.activo || A.carta) {
			d.espera = 0;
			return;
		}
		d.espera += dt;
		if(d.espera < 400)
			return;
		PulsarBoton(mainGame->btnReplayPause);
		d.activo = true;
		d.paso = -1;
		d.t = -1600; // que termine el mensaje en curso
		return;
	}
	const float t0 = d.t;
	d.t += dt;
	if(d.paso < 0) {
		if(d.t < 0)
			return;
		bool quieto = !E.activo && !A.carta;
		for(int p = 0; p < 2; ++p)
			for(auto c : mainGame->dField.mzone[p])
				if(c && c->is_moving)
					quieto = false;
		if(!quieto)
			return;
		d.m0 = MonDemo(0, 0); d.m1 = MonDemo(0, 1); d.m2 = MonDemo(0, 2);
		d.r0 = MonDemo(1, 0); d.r1 = MonDemo(1, 1);
		if(!d.m0 || !d.m1 || !d.r0 || !d.r1) {
			d.hecho = true;
			PulsarBoton(mainGame->btnReplayStart);
			return;
		}
		d.paso = 0;
		d.t = 0;
		IniciarPaso(0);
		return;
	}
	if(d.paso < NPASOS) {
		DuranteDemo(d.paso, d.t, t0);
		if(d.t >= PASOS[d.paso].dur) {
			TerminarPaso(d.paso);
			++d.paso;
			d.t = 0;
			if(d.paso < NPASOS)
				IniciarPaso(d.paso);
			else {
				d.hecho = true;
				d.activo = false;
				PulsarBoton(mainGame->btnReplayStart);
				return;
			}
		}
		// letrero con el nombre de la animacion
		const auto sz = mainGame->driver->getScreenSize();
		const float W = (float)sz.Width, H = (float)sz.Height;
		const std::wstring s = L"DEMO " + std::to_wstring(d.paso + 1) + L"/" + std::to_wstring(NPASOS) + L"  ·  " + PASOS[d.paso].nombre;
		const float ent = clamp01(d.t / 200.f);
		const int w = AnchoTexto(fNom, s) + (int)(H * 0.06f);
		const float y0 = H * 0.105f, y1 = H * 0.16f;
		const float x0 = W / 2 - w / 2.f, x1 = W / 2 + w / 2.f;
		RectV(x0, y0, x1, y1, SColor((irr::u32)(220 * ent), 28, 28, 30), SColor((irr::u32)(220 * ent), 10, 10, 12));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(230 * ent), 230, 180, 60));
		Texto(fNom, s, irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1), SColor((irr::u32)(255 * ent), 255, 215, 90), true);
	}
}

namespace {
// ---------------------------------------------------------------------------
// resplandor en vez de las lineas blancas de EDOPro: azul para lo que se puede escoger,
// amarillo con particulas para la casilla que esta debajo del raton
irr::video::ITexture* tMarco = nullptr;
bool marco_probado = false;
struct Marca { vector2df q[4]; int tipo; float fase; bool campo; };
std::vector<Marca> marcas_campo, marcas_carta;

bool HacerMarca(const irr::core::vector3df v[4], int tipo, float fase, std::vector<Marca>& lista) {
	if(!marco_probado) {
		marco_probado = true;
		tMarco = mainGame->driver->getTexture("./textures/fino/marco.png");
	}
	// la textura deja un margen alrededor de la carta: se agranda el cuadro por sus propios ejes
	const irr::core::vector3df c = (v[0] + v[1] + v[2] + v[3]) * 0.25f;
	irr::core::vector3df ex = ((v[1] - v[0]) + (v[3] - v[2])) * 0.25f;
	irr::core::vector3df ey = ((v[2] - v[0]) + (v[3] - v[1])) * 0.25f;
	// margen fijo (no proporcional) para que casillas y cartas tengan el mismo grosor de luz
	float lx = std::max(ex.getLength(), 0.01f);
	float ly = std::max(ey.getLength(), 0.01f);
	// en el tablero (field3.png) todos los huecos miden 0.70 x 1.00 y van centrados en su zona,
	// aunque la zona sea mas grande (monstruo/magia 1.1 x 1.2, mazo/cementerio/campo 0.8 x 1.2).
	// Se usa la misma medida en todas: la que calza con el hueco de los monstruos (0.711 x 1.128).
	if(&lista == &marcas_campo) {
		ex *= 0.3555f / lx;
		lx = 0.3555f;
		ey *= 0.564f / ly;
		ly = 0.564f;
	}
	const float kx = (lx + 0.18f) / lx, ky = (ly + 0.18f) / ly;
	Marca m;
	m.tipo = tipo;
	m.fase = fase;
	m.campo = &lista == &marcas_campo;
	const float sx[4] = { -1, 1, -1, 1 }, sy[4] = { -1, -1, 1, 1 };
	for(int k = 0; k < 4; ++k)
		m.q[k] = Pantalla(c + ex * (sx[k] * kx) + ey * (sy[k] * ky));
	lista.push_back(m);
	return true;
}

void DibujarMarca(const Marca& m) {
	if(!tMarco)
		return;
	const float seg = reloj / 1000.f;
	const float lat = 0.5f + 0.5f * std::sin(seg * 4.f + m.fase);
	const float alto = std::fabs((m.q[2] - m.q[0]).getLength()) + 1;
	SColor col;
	float a;
	switch(m.tipo) {
	case 1: col = SColor(255, 150, 215, 255); a = 1.f; break;               // escogida
	case 2: col = SColor(255, 70, 160, 255); a = 0.45f + 0.35f * lat; break;  // resaltada
	case 3: col = SColor(255, 255, 196, 60); a = 0.7f + 0.3f * lat; break;    // raton encima
	case 4: { // peligro senalado desde las insignias: el mismo resplandor, amarillo, titilando fuerte
		const float tit = 0.5f + 0.5f * std::sin(seg * 11.f + m.fase);
		col = SColor(255, 255, 215, 40);
		a = 0.55f + 0.45f * tit;
		break;
	}
	default: col = SColor(255, 50, 140, 255); a = 0.6f + 0.4f * lat; break;   // se puede escoger
	}
	Quad(tMarco, m.q, escala(col, a), true);
	if(m.tipo == 4) {
		// muy acentuado: dos capas mas y un halo grande alrededor
		Quad(tMarco, m.q, escala(col, a), true);
		vector2df g[4];
		const vector2df c0 = Bilineal(m.q, 0.5f, 0.5f);
		for(int k = 0; k < 4; ++k)
			g[k] = c0 + (m.q[k] - c0) * 1.12f;
		Quad(tMarco, g, escala(col, a * 0.8f), true);
		Brillo(c0, alto * 1.6f, escala(col, 0.35f * a));
	}
	if(m.campo)
		Quad(tMarco, m.q, escala(col, a * 0.8f), true); // en el tablero oscuro hace falta mas luz
	if(m.tipo == 3 || m.tipo == 4) {
		// brillo suave por dentro y particulas doradas que suben, como en las fases
		Brillo(Bilineal(m.q, 0.5f, 0.5f), alto * 0.9f, escala(col, 0.18f + 0.1f * lat));
		for(int k = 0; k < 8; ++k) {
			const float f = std::fmod(seg * 0.6f + k / 8.f, 1.f);
			const float u = 0.22f + 0.56f * std::fmod(k * 0.618f + 0.1f, 1.f) + std::sin(seg * 1.5f + k) * 0.03f;
			const vector2df p = Bilineal(m.q, u, 0.82f - f * 0.75f);
			Brillo(p, alto * (0.1f - f * 0.05f), escala(SColor(255, 255, 225, 130), std::sin(f * irr::core::PI)));
		}
	} else {
		// dos chispas que recorren el borde
		for(int k = 0; k < 2; ++k) {
			float f = std::fmod(seg * 0.35f + k * 0.5f + m.fase * 0.1f, 1.f) * 4;
			const float lado = std::floor(f), r = f - lado;
			const float i0 = 0.17f, i1 = 0.83f, j0 = 0.135f, j1 = 0.865f;
			float u, v;
			if(lado == 0) { u = i0 + (i1 - i0) * r; v = j0; }
			else if(lado == 1) { u = i1; v = j0 + (j1 - j0) * r; }
			else if(lado == 2) { u = i1 - (i1 - i0) * r; v = j1; }
			else { u = i0; v = j1 - (j1 - j0) * r; }
			Brillo(Bilineal(m.q, u, v), alto * 0.14f, escala(SColor(255, 190, 230, 255), 0.8f * a));
		}
	}
}

void DibujarMarcasCampo() {
	for(const auto& m : marcas_campo)
		DibujarMarca(m);
	marcas_campo.clear();
}
} // namespace
void DibujarMarcasCartas() {
	for(const auto& m : marcas_carta)
		DibujarMarca(m);
	marcas_carta.clear();
}

void MarcarZona(const irr::video::S3DVertex* v, int tipo) {
	if(!v)
		return;
	const irr::core::vector3df p[4] = { v[0].Pos, v[1].Pos, v[2].Pos, v[3].Pos };
	HacerMarca(p, tipo, (p[0].X + p[0].Y) * 2.f, marcas_campo);
}
void MarcarCarta(const irr::video::S3DVertex* v, int tipo) {
	const auto& M = mainGame->driver->getTransform(irr::video::ETS_WORLD);
	irr::core::vector3df p[4];
	for(int k = 0; k < 4; ++k) {
		p[k] = v[k].Pos;
		M.transformVect(p[k]);
	}
	HacerMarca(p, tipo, (p[0].X + p[0].Y) * 2.f, marcas_carta);
}

bool OcultaFino(const ClientCard* c) {
	return ocultas.count(c) > 0 || rotas.count(c) > 0;
}

void DibujarTablero() {
	if(!mainGame->dInfo.isInDuel)
		return;
	TexturasHUD();
	Texturas2();
	AurasCampo();
	DibujarMarcasCampo();
	DibujarAreas();
	DibujarFases();
}

bool Sonido(const char* nombre) {
	if(mainGame->dInfo.isCatchingUp)
		return false;
	return gSoundManager->PlayFile(epro::format("./sound/fino/{}.mp3", nombre));
}

bool SonidoDano() {
	if(mainGame->dInfo.isCatchingUp)
		return false;
	// de vez en cuando (1 de cada 100) suena el gracioso
	return Sonido(azar(0, 100) < 1.f ? "raro" : "baja_vida");
}

// sonidos escogidos en el Reproductor Fino: ./sound/fino/momentos/<clave>_<n>.mp3 (uno al azar si hay varios)
bool SonidoMomento(const char* clave) {
	if(mainGame->dInfo.isCatchingUp)
		return false;
	static std::unordered_map<std::string, int> cuantos;
	auto it = cuantos.find(clave);
	if(it == cuantos.end()) {
		int n = 0;
		while(std::ifstream(epro::format("./sound/fino/momentos/{}_{}.mp3", clave, n + 1)).good())
			n++;
		it = cuantos.emplace(clave, n).first;
	}
	if(it->second == 0)
		return false;
	const int cual = std::min(it->second, 1 + (int)azar(0, (float)it->second));
	return gSoundManager->PlayFile(epro::format("./sound/fino/momentos/{}_{}.mp3", clave, cual));
}

// golpe del choque segun el dano de batalla
bool SonidoGolpe(int dano) {
	return SonidoMomento(dano <= 0 ? "golpe_sin" : dano < 1000 ? "golpe_bajo" : dano < 2500 ? "golpe_medio" : "golpe_fuerte");
}

// activar segun el tipo de carta
bool SonidoActivar(uint32_t code) {
	const auto* d = gDataManager->GetCardData(code);
	const char* c = !d ? "act_monstruo" : (d->type & TYPE_TRAP) ? "act_trampa" : (d->type & TYPE_SPELL) ? "act_magia" : "act_monstruo";
	return SonidoMomento(c) || Sonido("activar");
}

// invocacion: la grande (Extra, sacrificio, nivel alto) tiene su propio sonido
bool SonidoInvocar(uint32_t code, const char* tipo, bool normal) {
	// la explosion solo para los del Extra Deck o con 3000+; el resto, el golpecito de la normal
	(void)tipo;
	(void)normal;
	if(InvocacionExplota(code))
		return SonidoMomento("inv_fuerte") || SonidoMomento("inv_especial");
	return SonidoMomento("inv_normal");
}

void FinDuelo() {
	lp_en_duelo = false;
	if(musica_tocando) {
		gSoundManager->StopMusic();
		musica_tocando = false;
	}
	musica_indice = -1;
	// la musica de EDOPro (menu, editor) vuelve como estaba
	if(musica_apago_edopro) {
		musica_apago_edopro = false;
		gGameConfig->enablemusic = true;
		gSoundManager->EnableMusic(true);
	}
}


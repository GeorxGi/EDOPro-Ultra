#include "../fino_internal.h"
#include "utils.h"

namespace ygo {
namespace fino {

// EDOPro Fino: insignias de peligros y lupa del mazo (se incluye dentro de namespace fino en fino_fx.cpp)
//  - Arriba a la derecha: insignias con lo que hay en el campo que te puede frenar (del rival y tuyo),
//    leyendo el texto de las cartas boca arriba. Al pasar el raton se marca en amarillo cada carta.
//    Se puede esconder y mostrar. Los dibujos van en textures/fino/insignias/<clave>.png (si no hay, sale un disco con letras).
//  - Lupa junto a tu mazo: muestra las cartas que te quedan en el mazo (sin orden) y la probabilidad de robarlas.

namespace {
struct Peligro {
	const char* clave;
	const wchar_t* nombre;
	const wchar_t* letras;
	SColor color;
};
const Peligro PELIGROS[] = {
	{ "omninegador", L"Omninegador", L"ON", SColor(255, 235, 60, 60) },
	{ "neg_magia", L"Niega mágicas / trampas", L"NM", SColor(255, 40, 170, 140) },
	{ "neg_monstruo", L"Niega efectos de monstruo", L"NE", SColor(255, 230, 130, 40) },
	{ "neg_invocacion", L"Niega invocaciones", L"NI", SColor(255, 200, 60, 200) },
	{ "destruye", L"Destruye en tu turno", L"DE", SColor(255, 220, 70, 30) },
	{ "destierra", L"Destierra en tu turno", L"DT", SColor(255, 110, 110, 230) },
	{ "rebota", L"Devuelve a la mano o al mazo", L"RB", SColor(255, 60, 150, 230) },
	{ "cementerio", L"Bloquea el cementerio", L"CM", SColor(255, 120, 120, 130) },
	{ "sin_invocar", L"Te impide invocar", L"SI", SColor(255, 170, 40, 90) },
	{ "control", L"Te quita el control", L"CT", SColor(255, 150, 90, 200) },
	{ "proteccion", L"Protegida (no se destruye o no se puede seleccionar)", L"PR", SColor(255, 215, 170, 60) },
	{ "boca_abajo", L"Cartas boca abajo", L"BA", SColor(255, 90, 80, 70) },
};
constexpr int NPELIGROS = (int)(sizeof(PELIGROS) / sizeof(PELIGROS[0]));

std::vector<ClientCard*> hallados[2][NPELIGROS]; // [0] = tuyo, [1] = rival
float peligros_t = 1e9f;
bool peligros_abierto = true;
int peligro_hover_j = -1, peligro_hover_k = -1;
irr::core::recti r_peligros_boton;
struct CajaInsignia { irr::core::recti r; int j, k; };
std::vector<CajaInsignia> cajas_insignia;
std::unordered_map<std::string, irr::video::ITexture*> tex_insignias;
std::unordered_map<uint32_t, uint32_t> cache_peligros; // codigo -> bits de categorias

irr::video::ITexture* TexInsignia(const char* clave) {
	auto it = tex_insignias.find(clave);
	if(it != tex_insignias.end())
		return it->second;
	irr::video::ITexture* t = nullptr;
	// primero el dibujo propio (Gemini); si no hay, el que viene hecho
	for(const char* carpeta : { "insignias", "insignias_base" }) {
		const std::string ruta = epro::format("./textures/fino/{}/{}.png", carpeta, clave);
		if(std::ifstream(ruta).good()) {
			t = mainGame->driver->getTexture(ruta.data());
			break;
		}
	}
	tex_insignias.emplace(clave, t);
	return t;
}

bool Tiene(const std::wstring& t, const wchar_t* s) { return t.find(s) != std::wstring::npos; }

// Lee el texto de la carta frase por frase: cada regla tiene que cumplirse dentro de la MISMA frase
// y tiene que ir contra el rival (no cuentan las restricciones que la carta se pone a si misma).
bool TieneAlguno(const std::wstring& t, std::initializer_list<const wchar_t*> l) {
	for(auto* s : l)
		if(Tiene(t, s))
			return true;
	return false;
}

// tabla hecha por herramientas/analizar_peligros.py leyendo el codigo Lua de cada carta
struct InfoPeligro { uint32_t bits; std::string prot; uint32_t nombre = 0; };
std::unordered_map<uint32_t, InfoPeligro> tabla_peligros;
bool tabla_cargada = false;

const InfoPeligro* BuscarTabla(uint32_t code) {
	if(!tabla_cargada) {
		tabla_cargada = true;
		std::ifstream f("./textures/fino/peligros.tsv");
		std::string linea;
		while(std::getline(f, linea)) {
			const auto t1 = linea.find('	');
			const auto t2 = t1 == std::string::npos ? std::string::npos : linea.find('	', t1 + 1);
			if(t2 == std::string::npos)
				continue;
			const auto t3 = linea.find('	', t2 + 1);
			InfoPeligro I{ (uint32_t)std::strtoul(linea.c_str() + t1 + 1, nullptr, 10), linea.substr(t2 + 1, t3 == std::string::npos ? std::string::npos : t3 - t2 - 1) };
			if(t3 != std::string::npos)
				I.nombre = (uint32_t)std::strtoul(linea.c_str() + t3 + 1, nullptr, 10);
			tabla_peligros[(uint32_t)std::strtoul(linea.c_str(), nullptr, 10)] = I;
		}
	}
	auto it = tabla_peligros.find(code);
	if(it == tabla_peligros.end())
		if(const auto* d = gDataManager->GetCardData(code); d && d->alias)
			it = tabla_peligros.find(d->alias);
	return it == tabla_peligros.end() ? nullptr : &it->second;
}

uint32_t ClasificarTexto(uint32_t code);
uint32_t Clasificar(uint32_t code) {
	if(const auto* I = BuscarTabla(code))
		return I->bits;
	// sin script conocido: se adivina por el texto, pero sin escudo (no se sabe a quien protege)
	return ClasificarTexto(code) & ~(1u << 10);
}

uint32_t ClasificarTexto(uint32_t code) {
	auto it = cache_peligros.find(code);
	if(it != cache_peligros.end())
		return it->second;
	uint32_t bits = 0;
	const auto* d = gDataManager->GetCardData(code);
	const auto tv = gDataManager->GetText(code);
	std::wstring t(tv.data(), tv.size());
	for(auto& ch : t)
		ch = (wchar_t)towlower(ch);
	const uint32_t tipo = d ? d->type : 0;
	const bool rapido = Tiene(t, L"quick effect") || Tiene(t, L"efecto rápido") || (tipo & TYPE_TRAP) || (tipo & TYPE_QUICKPLAY) ||
						Tiene(t, L"during your opponent's turn") || Tiene(t, L"during either player's turn");
	auto Pon = [&](int k) { bits |= 1u << k; };
	// partir en frases
	std::vector<std::wstring> frases;
	std::wstring f;
	for(wchar_t ch : t) {
		if(ch == L'.' || ch == L'\n' || ch == L'\r' || ch == L'\x25cf') {
			if(!f.empty())
				frases.push_back(f);
			f.clear();
		} else
			f += ch;
	}
	if(!f.empty())
		frases.push_back(f);
	for(const auto& s : frases) {
		const bool contra_rival = TieneAlguno(s, { L"your opponent", L"opponent's", L"on the field", L"adversario", L"en el campo" });
		if(TieneAlguno(s, { L"negate", L"niega" })) {
			const bool niega_activacion = TieneAlguno(s, { L"activation", L"is activated", L"effect is activated", L"activa" });
			if(TieneAlguno(s, { L"card or effect", L"card, or monster effect", L"spell/trap card, or monster effect", L"carta o efecto" }))
				Pon(0);
			else if(niega_activacion || contra_rival) {
				if(TieneAlguno(s, { L"spell", L"trap", L"mágica", L"trampa" }))
					Pon(1);
				if(TieneAlguno(s, { L"monster effect", L"efecto de monstruo" }))
					Pon(2);
			}
			if(TieneAlguno(s, { L"negate the summon", L"negate the normal summon", L"negate the special summon", L"negate the normal or special summon", L"niega la invocaci" }))
				Pon(3);
		}
		if(rapido && contra_rival) {
			if(TieneAlguno(s, { L"destroy it", L"destroy them", L"destroy that", L"destroy 1", L"destroy 2", L"destroy up to", L"destroy all", L"destroy as many", L"destruye" }))
				Pon(4);
			if(!Tiene(s, L"banish this card") && TieneAlguno(s, { L"banish it", L"banish them", L"banish that", L"banish 1", L"banish 2", L"banish up to", L"banish all", L"destierra" }))
				Pon(5);
			if(TieneAlguno(s, { L"return it to the hand", L"return them to the hand", L"return that card to the hand", L"return that monster to the hand", L"to the owner's hand", L"shuffle it into the deck",
								L"shuffle them into the deck", L"into the main deck", L"a la mano" }))
				Pon(6);
		}
		// bloqueo de cementerio de verdad (Macro Cosmos, Fisura Dimensional, Valle Necro...)
		if(TieneAlguno(s, { L"banished instead", L"banish it instead", L"banish them instead", L"cards in the gy cannot", L"cards in the graveyard cannot", L"monsters in the gy cannot",
							L"cards in your opponent's gy cannot", L"effects of cards in the gy", L"activated in the gy", L"cannot activate the effects of cards in the gy", L"en su lugar" }))
			Pon(7);
		// solo si se lo prohibe al rival (o a ambos), no a si mismo
		if(TieneAlguno(s, { L"your opponent cannot special summon", L"your opponent cannot normal", L"your opponent cannot summon", L"neither player can special summon",
							L"neither player can summon", L"neither player can normal", L"players cannot special summon", L"players cannot summon", L"el adversario no puede invocar" }))
			Pon(8);
		if(TieneAlguno(s, { L"take control", L"gain control", L"toma el control" }))
			Pon(9);
		if(TieneAlguno(s, { L"cannot be destroyed", L"cannot be targeted", L"unaffected by", L"no puede ser destruida", L"no es afectad" }))
			Pon(10);
	}
	cache_peligros.emplace(code, bits);
	return bits;
}

bool EsDelArquetipo(const ClientCard* c, uint32_t set) {
	const auto* d = gDataManager->GetCardData(c->code);
	if(!d)
		return false;
	for(uint16_t sc : d->setcodes)
		if((sc & 0xfff) == (set & 0xfff) && (sc & set) == set)
			return true;
	return false;
}

// la carta se llama asi en el campo (su codigo, su alias o el nombre que toma, como el Caballero Dragon = Mago Oscuro)
bool NombreEs(const ClientCard* c, uint32_t n) {
	if(c->code == n || c->alias == n)
		return true;
	const auto* I = BuscarTabla(c->code);
	return I && I->nombre == n;
}

// pone el escudo en la carta que de verdad queda protegida, no en la que da la proteccion
void MarcarProtegidas(int p, ClientCard* fuente) {
	auto& v = hallados[p][10];
	auto Poner = [&](ClientCard* c) {
		if(c && std::find(v.begin(), v.end(), c) == v.end())
			v.push_back(c);
	};
	const auto* I = BuscarTabla(fuente->code);
	if(!I)
		return;
	auto& F = mainGame->dField;
	size_t i = 0;
	while(i < I->prot.size()) {
		auto j = I->prot.find(';', i);
		if(j == std::string::npos)
			j = I->prot.size();
		const std::string regla = I->prot.substr(i, j - i);
		i = j + 1;
		if(regla == "S" || regla == "D")
			Poner(fuente);
		else if(regla == "E")
			Poner(fuente->equipTarget);
		else if(regla.rfind("C:", 0) == 0 || regla.rfind("T:", 0) == 0) {
			std::vector<uint32_t> nums;
			for(size_t k = 2; k < regla.size();) {
				auto e = regla.find(',', k);
				if(e == std::string::npos)
					e = regla.size();
				nums.push_back((uint32_t)std::strtoul(regla.substr(k, e - k).c_str(), nullptr, 0));
				k = e + 1;
			}
			for(auto* c : F.mzone[p]) {
				if(!c || (c->position & POS_FACEDOWN) || !c->code)
					continue;
				bool ok = false;
				for(uint32_t n : nums)
					ok = ok || (regla[0] == 'C' ? NombreEs(c, n) : EsDelArquetipo(c, n));
				if(ok)
					Poner(c);
			}
		} else if(regla.rfind("F:", 0) == 0) {
			// F:<m|s|ms>:<raza>:<atributo>:<tipo>:<sin_si_misma>
			std::vector<std::string> pz;
			size_t k = 2;
			while(true) {
				auto e = regla.find(':', k);
				pz.push_back(regla.substr(k, e == std::string::npos ? std::string::npos : e - k));
				if(e == std::string::npos)
					break;
				k = e + 1;
			}
			if(pz.size() < 5)
				continue;
			const uint64_t raza = std::strtoull(pz[1].c_str(), nullptr, 10);
			const uint32_t attr = (uint32_t)std::strtoul(pz[2].c_str(), nullptr, 10), tipo = (uint32_t)std::strtoul(pz[3].c_str(), nullptr, 10);
			const bool sin_si = pz[4] == "1";
			auto Revisar = [&](ClientCard* c) {
				if(!c || (c->position & POS_FACEDOWN) || !c->code || (sin_si && c == fuente))
					return;
				const auto* d = gDataManager->GetCardData(c->code);
				if(!d)
					return;
				if((raza && !(d->race & raza)) || (attr && !(d->attribute & attr)) || (tipo && !(d->type & tipo)))
					return;
				Poner(c);
			};
			if(pz[0].find('m') != std::string::npos)
				for(auto* c : F.mzone[p])
					Revisar(c);
			if(pz[0].find('s') != std::string::npos)
				for(auto* c : F.szone[p])
					Revisar(c);
		}
	}
}

void AnalizarCampo() {
	auto& F = mainGame->dField;
	for(int p = 0; p < 2; ++p) {
		for(auto& v : hallados[p])
			v.clear();
		const int quien = p; // 0 = tu lado, 1 = rival
		for(auto* lista : { &F.mzone[quien], &F.szone[quien] }) {
			for(auto* c : *lista) {
				if(!c)
					continue;
				if(c->position & POS_FACEDOWN) {
					if(lista == &F.szone[quien])
						hallados[p][11].push_back(c);
					continue;
				}
				if(!c->code)
					continue;
				const uint32_t bits = Clasificar(c->code);
				for(int k = 0; k < NPELIGROS; ++k)
					if(k != 10 && (bits & (1u << k)))
						hallados[p][k].push_back(c);
				if(bits & (1u << 10))
					MarcarProtegidas(p, c);
			}
		}
	}
}

// ---------------- lupa del mazo ----------------
bool mazo_abierto = false;
irr::core::recti r_lupa, r_mazo_panel, r_mazo_cerrar;
float mazo_scroll = 0, mazo_max_scroll = 0;
struct Restante { uint32_t code; int n; };
std::vector<Restante> restantes;
int mazo_total = 0;
struct CajaMazo { irr::core::recti r; uint32_t code; };
std::vector<CajaMazo> cajas_mazo;

void CalcularRestantes() {
	restantes.clear();
	std::unordered_map<uint32_t, int> cuenta;
	for(const auto* cd : gdeckManager->sent_deck.main)
		if(cd)
			cuenta[cd->code]++;
	// se quitan las tuyas que ya se vieron fuera del mazo (mano, campo, cementerio, desterradas, materiales...)
	auto& F = mainGame->dField;
	auto Quitar = [&](const ClientCard* c) {
		if(!c || !c->code || c->owner != 0 || c->location == LOCATION_DECK)
			return;
		auto it = cuenta.find(c->code);
		if(it == cuenta.end() && c->alias)
			it = cuenta.find(c->alias);
		if(it != cuenta.end() && it->second > 0)
			it->second--;
	};
	for(int p = 0; p < 2; ++p) {
		for(auto* lista : { &F.hand[p], &F.mzone[p], &F.szone[p], &F.grave[p], &F.remove[p], &F.extra[p] })
			for(auto* c : *lista) {
				Quitar(c);
				if(c && (lista == &F.mzone[p] || lista == &F.szone[p]))
					for(auto* o : c->overlayed)
						Quitar(o);
			}
	}
	for(auto& kv : cuenta)
		if(kv.second > 0)
			restantes.push_back({ kv.first, kv.second });
	std::sort(restantes.begin(), restantes.end(), [](const Restante& a, const Restante& b) {
		if(a.n != b.n)
			return a.n > b.n;
		return gDataManager->GetName(a.code) < gDataManager->GetName(b.code);
	});
	mazo_total = (int)F.deck[0].size();
}

void DibujarLupa(float s) {
	auto g = mainGame;
	r_lupa = irr::core::recti();
	// prueba: FINO_VER_MAZO deja verla (y abierta) tambien en la repeticion
	static const bool prueba = _wgetenv(L"FINO_VER_MAZO") != nullptr;
	if(prueba)
		mazo_abierto = true;
	if((!prueba && (g->dInfo.isReplay || g->dInfo.player_type >= 7)) || gdeckManager->sent_deck.main.empty())
		return;
	const auto& v = matManager.getDeck()[0];
	vector2df q[4];
	for(int i = 0; i < 4; ++i)
		q[i] = Pantalla(v[i].Pos);
	float x1 = q[0].X, y0 = q[0].Y, y1 = q[0].Y;
	for(auto& p : q) {
		x1 = std::max(x1, p.X);
		y0 = std::min(y0, p.Y);
		y1 = std::max(y1, p.Y);
	}
	const float d = 26 * s, cx = x1 + d * 0.75f, cy = (y0 + y1) / 2;
	r_lupa = irr::core::recti((int)(cx - d / 2), (int)(cy - d / 2), (int)(cx + d / 2), (int)(cy + d / 2));
	const bool encima = r_lupa.isPointInside(g->device->getCursorControl()->getPosition());
	if(MedallaAtlas(54, cx, cy, d, encima ? 1.f : 0.f, mazo_abierto))
		return;
	if(mazo_abierto || encima)
		Brillo({ cx, cy }, d * 2.f, SColor(255, 255, 200, 90));
	Icono(tDisco, cx, cy, d * 1.08f, SColor(255, 215, 165, 45));
	Icono(tDisco, cx, cy, d * 0.92f, mazo_abierto ? SColor(255, 200, 145, 25) : SColor(255, 30, 30, 34));
	IconoAtlas(54, cx, cy, d * 0.55f, SColor(255, 255, 235, 180));
}

void DibujarPanelMazo(float s) {
	auto g = mainGame;
	cajas_mazo.clear();
	r_mazo_panel = irr::core::recti();
	r_mazo_cerrar = irr::core::recti();
	if(!mazo_abierto || r_lupa.getWidth() <= 0)
		return;
	static float recalc = 0;
	recalc += (float)std::min<uint32_t>(g->delta_time, 50);
	if(recalc > 400 || restantes.empty()) {
		recalc = 0;
		CalcularRestantes();
	}
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const int cols = 5;
	const float cw = 54 * s, ch = cw * 1.46f, gap = 8 * s, eti = 16 * s;
	const float ancho = cols * cw + (cols + 1) * gap + 10 * s;
	const float x1 = W - 70 * s, x0 = x1 - ancho, y0 = H * 0.22f, y1 = H * 0.86f;
	r_mazo_panel = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);
	FondoPanel(x0, y0, x1, y1, 1);
	{
		// boton de cerrar (X) arriba a la derecha del panel
		const float b = 22 * s, bx = x1 - b * 0.5f - 7 * s, by = y0 + b * 0.5f + 7 * s;
		r_mazo_cerrar = irr::core::recti((int)(bx - b * 0.75f), (int)(by - b * 0.75f), (int)(bx + b * 0.75f), (int)(by + b * 0.75f));
		const bool enc = r_mazo_cerrar.isPointInside(g->device->getCursorControl()->getPosition());
		if(enc)
			Brillo({ bx, by }, b * 2.f, SColor(255, 255, 90, 70));
		Icono(tDisco, bx, by, b * 1.08f, SColor(255, 215, 165, 45));
		Icono(tDisco, bx, by, b * 0.92f, enc ? SColor(255, 190, 50, 40) : SColor(255, 34, 34, 40));
		const float k = b * 0.22f, gx = std::max(2.f, 2.4f * s);
		Linea(bx - k, by - k, bx + k, by + k, gx, SColor(255, 245, 240, 230));
		Linea(bx - k, by + k, bx + k, by - k, gx, SColor(255, 245, 240, 230));
	}
	if(fNom)
		Texto(fNom, L"Te quedan en el mazo", irr::core::recti((int)x0, (int)(y0 + 6 * s), (int)x1, (int)(y0 + 30 * s)), SColor(255, 255, 210, 100), true);
	if(fMini)
		Texto(fMini, epro::format(L"{} cartas · sin orden · % = probabilidad de robarla ahora", mazo_total),
			  irr::core::recti((int)x0, (int)(y0 + 30 * s), (int)x1, (int)(y0 + 46 * s)), SColor(255, 190, 195, 205), true);
	const irr::core::recti clip((int)x0 + 2, (int)(y0 + 52 * s), (int)x1 - 2, (int)(y1 - 6 * s));
	const int filas = ((int)restantes.size() + cols - 1) / cols;
	const float alto_total = filas * (ch + eti + gap);
	mazo_max_scroll = std::max(0.f, alto_total - clip.getHeight());
	mazo_scroll = std::max(0.f, std::min(mazo_scroll, mazo_max_scroll));
	const auto m = g->device->getCursorControl()->getPosition();
	g->driver->enableMaterial2D(true);
	static int mazo_hover_antes = -1; // sonido al pasar por encima, como las cartas de la mano
	int mazo_hover = -1;
	for(size_t i = 0; i < restantes.size(); ++i) {
		const float cx0 = x0 + 5 * s + gap + (i % cols) * (cw + gap);
		const float cy0 = clip.UpperLeftCorner.Y + (i / cols) * (ch + eti + gap) - mazo_scroll;
		if(cy0 + ch + eti < clip.UpperLeftCorner.Y || cy0 > clip.LowerRightCorner.Y)
			continue;
		const irr::core::recti rc((int)cx0, (int)cy0, (int)(cx0 + cw), (int)(cy0 + ch));
		const bool encima = rc.isPointInside(m) && clip.isPointInside(m);
		if(encima) {
			mazo_hover = (int)i;
			Brillo({ cx0 + cw / 2, cy0 + ch / 2 }, ch * 1.3f, SColor(255, 255, 200, 90));
		}
		const bool entera = cy0 >= clip.UpperLeftCorner.Y && cy0 + ch <= clip.LowerRightCorner.Y;
		if(entera) // completa a la vista: en 3D; cortada por el borde: plana y recortada
			CartaPanel3D(100 + (int)i, g->imageManager.GetTextureCard(restantes[i].code, imgType::ART), cx0, cy0, cw, ch, restantes[i].code, 1.f, false, 1.06f, true);
		else if(auto tex = g->imageManager.GetTextureCard(restantes[i].code, imgType::THUMB))
			g->driver->draw2DImage(tex, rc, irr::core::recti(irr::core::vector2di(0, 0), tex->getOriginalSize()), &clip);
		cajas_mazo.push_back({ rc, restantes[i].code });
		const int pct = mazo_total > 0 ? (int)std::lround(100.f * restantes[i].n / mazo_total) : 0;
		if(fMini)
			Texto(fMini, epro::format(L"x{} · {}%", restantes[i].n, pct), irr::core::recti((int)cx0 - 4, (int)(cy0 + ch), (int)(cx0 + cw + 4), (int)(cy0 + ch + eti)),
				  SColor(255, 240, 230, 200), true, &clip);
	}
	if(mazo_hover != mazo_hover_antes && mazo_hover >= 0)
		SonidoMomento("boton_raton");
	mazo_hover_antes = mazo_hover;
	if(mazo_max_scroll > 0) {
		const float sx = x1 - 5 * s, sy0 = (float)clip.UpperLeftCorner.Y, sy1 = (float)clip.LowerRightCorner.Y;
		Linea(sx, sy0, sx, sy1, 2, SColor(70, 200, 205, 215));
		const float h = (sy1 - sy0) * clip.getHeight() / (clip.getHeight() + mazo_max_scroll);
		const float pos = sy0 + (sy1 - sy0 - h) * (mazo_scroll / mazo_max_scroll);
		Linea(sx, pos, sx, pos + h, 4, SColor(220, 225, 228, 235));
	}
}
} // namespace

void DibujarPeligros() {
	auto g = mainGame;
	if(!g->dInfo.isInDuel) {
		cache_peligros.clear();
		mazo_abierto = false;
		restantes.clear();
		return;
	}
	FuentesHUD();
	FuentesPanel();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	peligros_t += dt;
	if(peligros_t > 300) {
		peligros_t = 0;
		AnalizarCampo();
	}
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const auto m = g->device->getCursorControl()->getPosition();
	cajas_insignia.clear();
	// siempre a la vista, arriba: los del rival entre el contador de turno y su vida, los tuyos entre tu vida y el contador
	r_peligros_boton = irr::core::recti();
	peligro_hover_j = peligro_hover_k = -1;
	float hover_cx = 0, abajo_max = 0;
	{
		const float d = 30 * s, paso = d + 7 * s, y0 = 10 * s;
		for(int j = 1; j >= 0; --j) {
			std::vector<int> ks;
			for(int k = 0; k < NPELIGROS; ++k)
				if(!hallados[j][k].empty())
					ks.push_back(k);
			if(ks.empty())
				continue;
			// zona libre de ese lado
			const float za = j ? W / 2 + 52 * s : 170 * s, zb = j ? W - 170 * s : W / 2 - 52 * s;
			const int por_fila = std::max(1, std::min(6, (int)((zb - za) / paso))); // 16 Miller: grupos de 6 como maximo
			const int nk = (int)ks.size(), filas = (nk + por_fila - 1) / por_fila;
			for(int n = 0; n < nk; ++n) {
				const int fila = n / por_fila, col = n % por_fila;
				const int en_fila = (fila == filas - 1) ? nk - fila * por_fila : por_fila;
				const float cx = (za + zb) / 2 + (col - (en_fila - 1) / 2.f) * paso, cy = y0 + d / 2 + fila * paso;
				const int k = ks[n];
				const auto& P = PELIGROS[k];
				const irr::core::recti rc((int)(cx - d / 2), (int)(cy - d / 2), (int)(cx + d / 2), (int)(cy + d / 2));
				const bool encima = rc.isPointInside(m);
				abajo_max = std::max(abajo_max, cy + d / 2);
				if(encima) {
					peligro_hover_j = j;
					peligro_hover_k = k;
					hover_cx = cx;
					Brillo({ cx, cy }, d * 2.2f, escala(P.color, 0.8f));
				}
				if(auto t = TexInsignia(P.clave)) {
					alfa_textura = true;
					Icono(tDisco, cx, cy + d * 0.07f, d * 1.02f, SColor(150, 0, 0, 0));
					alfa_textura = false;
					const vector2df q[4] = { { cx - d / 2, cy - d / 2 }, { cx + d / 2, cy - d / 2 }, { cx - d / 2, cy + d / 2 }, { cx + d / 2, cy + d / 2 } };
					const SColor b(255, 255, 255, 255);
					const SColor cs[4] = { b, b, b, b };
					alfa_textura = true;
					Quad4(t, q, cs, false, irr::core::rectf(0, 0, 1, 1));
					alfa_textura = false;
				} else {
					Icono(tDisco, cx, cy, d * 1.06f, SColor(255, 215, 170, 60));
					Icono(tDisco, cx, cy, d * 0.92f, Oscuro(P.color, 0.75f));
					Icono(tDisco, cx, cy - d * 0.18f, d * 0.5f, escala(SColor(255, 255, 255, 255), 0.15f), true);
					if(fMini)
						Texto(fMini, P.letras, rc, SColor(255, 255, 255, 255), true);
				}
				// cuantas hay
				if(hallados[j][k].size() > 1) {
					const float nx = cx + d * 0.36f, ny = cy + d * 0.34f, nd = d * 0.46f;
					Icono(tDisco, nx, ny, nd, SColor(255, 20, 18, 22));
					Icono(tDisco, nx, ny, nd * 0.82f, j ? SColor(255, 200, 50, 40) : SColor(255, 200, 145, 25));
					if(fMini)
						Texto(fMini, std::to_wstring(hallados[j][k].size()), irr::core::recti((int)(nx - nd / 2), (int)(ny - nd / 2), (int)(nx + nd / 2), (int)(ny + nd / 2)), SColor(255, 255, 255, 255), true);
				}
				cajas_insignia.push_back({ rc, j, k });
			}
		}
		float y = abajo_max + 6 * s;
		// prueba: FINO_VER_PELIGRO hace como si el raton estuviera sobre la primera insignia
		static const bool prueba = _wgetenv(L"FINO_VER_PELIGRO") != nullptr;
		if(prueba && peligro_hover_k < 0 && !cajas_insignia.empty()) {
			peligro_hover_j = cajas_insignia.back().j;
			peligro_hover_k = cajas_insignia.back().k;
		}
		// al pasar el raton: nombre y cartas, y se marcan en el campo
		if(peligro_hover_k >= 0) {
			const auto& lista = hallados[peligro_hover_j][peligro_hover_k];
			std::wstring txt = PELIGROS[peligro_hover_k].nombre;
			for(auto* c : lista)
				if(c->code)
					txt += L"\n• " + std::wstring(gDataManager->GetName(c->code));
			if(fMini) {
				std::vector<std::wstring> lineas;
				size_t ini = 0;
				while(ini <= txt.size()) {
					const size_t fin = txt.find(L'\n', ini);
					lineas.push_back(txt.substr(ini, fin == std::wstring::npos ? std::wstring::npos : fin - ini));
					if(fin == std::wstring::npos)
						break;
					ini = fin + 1;
				}
				int w = 0;
				for(auto& l : lineas)
					w = std::max(w, AnchoTexto(fMini, l));
				const float lh = 17 * s, ancho = w + 20 * s;
				const float tx0 = std::clamp((hover_cx > 0 ? hover_cx : W / 2) - ancho / 2, 4 * s, W - 4 * s - ancho), tx1 = tx0 + ancho, ty0 = y, ty1 = ty0 + lineas.size() * lh + 10 * s;
				RectV(tx0, ty0, tx1, ty1, SColor(240, 30, 30, 33), SColor(240, 14, 14, 16));
				Contorno(tx0, ty0, tx1 - 1, ty1 - 1, 1, escala(PELIGROS[peligro_hover_k].color, 1));
				float ly = ty0 + 5 * s;
				for(size_t i = 0; i < lineas.size(); ++i) {
					Texto(fMini, lineas[i], irr::core::recti((int)(tx0 + 10 * s), (int)ly, (int)tx1, (int)(ly + lh)), i ? SColor(255, 235, 235, 240) : SColor(255, 255, 215, 110));
					ly += lh;
				}
			}
		}
	}
	DibujarLupa(s);
	DibujarPanelMazo(s);
}

bool ClicPeligros(const irr::SEvent& ev) {
	// Esc cierra el visor del mazo
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT && ev.KeyInput.PressedDown && ev.KeyInput.Key == irr::KEY_ESCAPE && mazo_abierto) {
		mazo_abierto = false;
		return true;
	}
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	if(mazo_abierto && ev.MouseInput.Event == irr::EMIE_RMOUSE_LEFT_UP) {
		mazo_abierto = false; // clic derecho tambien lo cierra
		return true;
	}
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(r_peligros_boton.isPointInside(p)) {
			peligros_abierto = !peligros_abierto;
			SonidoMomento("boton_raton");
			return true;
		}
		if(mazo_abierto && r_mazo_cerrar.isPointInside(p)) {
			mazo_abierto = false;
			SonidoMomento("boton_raton");
			return true;
		}
		if(r_lupa.isPointInside(p)) {
			mazo_abierto = !mazo_abierto;
			mazo_scroll = 0;
			restantes.clear();
			SonidoMomento("boton_raton");
			return true;
		}
		if(mazo_abierto && r_mazo_panel.isPointInside(p))
			return true;
		for(const auto& c : cajas_insignia)
			if(c.r.isPointInside(p))
				return true;
		return false;
	case irr::EMIE_MOUSE_MOVED:
		if(mazo_abierto && r_mazo_panel.isPointInside(p)) {
			for(const auto& c : cajas_mazo)
				if(c.r.isPointInside(p) && mainGame->showingcard != c.code)
					mainGame->ShowCardInfo(c.code);
		}
		return false;
	case irr::EMIE_MOUSE_WHEEL:
		if(mazo_abierto && r_mazo_panel.isPointInside(p)) {
			mazo_scroll -= ev.MouseInput.Wheel * 60.f;
			return true;
		}
		return false;
	case irr::EMIE_LMOUSE_LEFT_UP:
		return (mazo_abierto && (r_mazo_panel.isPointInside(p) || r_mazo_cerrar.isPointInside(p))) || r_peligros_boton.isPointInside(p) || r_lupa.isPointInside(p);
	default:
		return false;
	}
}

bool PeligroResaltado(const ClientCard* c) {
	if(peligro_hover_j < 0 || peligro_hover_k < 0 || !c)
		return false;
	for(auto* x : hallados[peligro_hover_j][peligro_hover_k])
		if(x == c)
			return true;
	return false;
}

} // namespace fino
} // namespace ygo

// ============================================================================
// Animaciones del duelo estilo Master Duel (se incluye al final de fino_fx.cpp):
// robo, viajes al cementerio / mano / mazo / destierro, volteos, activacion,
// cadena ("CHAIN") y resolucion ("RESOLVE"). Ademas la barra de botones redondos.
// ============================================================================
namespace {
irr::video::ITexture* tAtlas = nullptr;
bool atlas_probado = false;
irr::video::ITexture* Atlas() {
	if(!atlas_probado) {
		atlas_probado = true;
		tAtlas = mainGame->driver->getTexture("./textures/fino/iconos.png");
	}
	return tAtlas;
}
// icono del atlas (8x8 celdas): 0-25 razas, 26-38 botones, 40 nivel, 41 rango
void IconoAtlas(int celda, float cx, float cy, float tam, SColor c) {
	auto t = Atlas();
	if(!t || celda < 0)
		return;
	const float u0 = (celda % 8) / 8.f, v0 = (celda / 8) / 8.f;
	const vector2df q[4] = { { cx - tam / 2, cy - tam / 2 }, { cx + tam / 2, cy - tam / 2 }, { cx - tam / 2, cy + tam / 2 }, { cx + tam / 2, cy + tam / 2 } };
	const SColor cols[4] = { c, c, c, c };
	alfa_textura = true;
	Quad4(t, q, cols, false, irr::core::rectf(u0 + 0.002f, v0 + 0.002f, u0 + 0.123f, v0 + 0.123f));
	alfa_textura = false;
}
// medallas a color hechas con Gemini (textures/fino/medallas/<nombre>.png). Si no esta el archivo, se usa el icono blanco de siempre.
std::unordered_map<std::string, irr::video::ITexture*> medallas_tex;
irr::video::ITexture* TexMedalla(const std::string& nombre) {
	auto it = medallas_tex.find(nombre);
	if(it != medallas_tex.end())
		return it->second;
	irr::video::ITexture* t = nullptr;
	const std::string ruta = "./textures/fino/medallas/" + nombre + ".png";
	if(std::ifstream(ruta).good())
		t = mainGame->driver->getTexture(ruta.c_str());
	medallas_tex[nombre] = t;
	return t;
}
// medalla en lugar de disco + icono; devuelve false si esa celda no tiene medalla
bool MedallaAtlas(int celda, float cx, float cy, float d, float hover, bool presionado, float alfa = 1, bool apagada = false) {
	auto t = TexMedalla(std::to_string(celda));
	if(!t)
		return false;
	const irr::u32 A = (irr::u32)(255 * alfa);
	if(presionado)
		Brillo({ cx, cy }, d * 2.2f, escala(SColor(255, 255, 190, 60), 0.9f * alfa));
	else if(hover > 0.01f)
		Brillo({ cx, cy }, d * 2.1f, escala(SColor(255, 255, 196, 60), 0.5f * hover * alfa));
	alfa_textura = true;
	Icono(tDisco, cx, cy + d * 0.07f, d * 1.16f, SColor((irr::u32)(150 * alfa), 0, 0, 0));
	alfa_textura = false;
	const irr::u32 v = apagada ? 120 : 255;
	Icono(t, cx, cy, d * 1.14f, SColor(A, v, v, v));
	if(hover > 0.01f || presionado)
		Icono(t, cx, cy, d * 1.14f, escala(SColor(255, 255, 255, 255), (presionado ? 0.3f : 0.22f * hover) * alfa), true);
	return true;
}

// boton cuadrado de Gemini (./textures/fino/botones/<celda>.png); false si no hay
bool BotonAtlas(int celda, float cx, float cy, float d, float hover, bool presionado, float alfa = 1) {
	auto t = TexFino("botones/" + std::to_string(celda));
	if(!t)
		return false;
	const float tam = d * 1.12f * (presionado ? 0.93f : 1.f + 0.05f * hover);
	if(presionado)
		Brillo({ cx, cy }, d * 2.f, escala(SColor(255, 90, 170, 255), 0.8f * alfa));
	else if(hover > 0.01f)
		Brillo({ cx, cy }, d * 2.f, escala(SColor(255, 110, 180, 255), 0.45f * hover * alfa));
	// sombra debajo, el boton se hunde al apretarlo
	RectV(cx - tam * 0.46f, cy - tam * 0.40f + d * 0.08f, cx + tam * 0.46f, cy + tam * 0.52f + d * 0.04f, SColor((irr::u32)(110 * alfa), 0, 0, 0), SColor((irr::u32)(60 * alfa), 0, 0, 0));
	const float dy = presionado ? d * 0.04f : -d * 0.02f * hover;
	const irr::u32 v = presionado ? 200 : 255;
	Icono(t, cx, cy + dy, tam, SColor((irr::u32)(255 * alfa), v, v, v));
	if(hover > 0.01f && !presionado)
		Icono(t, cx, cy + dy, tam, escala(SColor(255, 255, 255, 255), 0.18f * hover * alfa), true);
	return true;
}

int CeldaRaza(uint64_t raza) {
	for(int i = 0; i < 26; ++i)
		if(raza & (1ull << i))
			return i;
	return -1;
}

bool AnimOff() { return gGameConfig->quick_animation || mainGame->dInfo.isCatchingUp; }
int AFrames(float ms) { return (int)std::ceil(ms * 60.f / 1000.f); }

enum { V_CEMENTERIO, V_DESTIERRO, V_MANO, V_MAZO, V_ROBO, V_VOLTEO, V_GIRO, V_COLOCAR, V_CONTROL, V_MATERIAL, V_CAMPO };
struct Viaje {
	const ClientCard* carta;
	int tipo;
	float t, dur;
	irr::core::vector3df destino;
	vector2df rastro[10];
	int nr;
	float rt;
};
std::vector<Viaje> viajes;
std::unordered_map<const ClientCard*, bool> rotas; // cartas rotas que viajan invisibles

enum { FX_REMOLINO, FX_DESTELLO, FX_ARO };
struct Fx { int tipo; irr::core::vector3df pos; float t, dur; SColor col; };
std::vector<Fx> efectos;

// brillo de activacion sobre la carta
struct Carga { const ClientCard* carta = nullptr; float t = 0, dur = 0; SColor col; } K;

// letrero de cadena / resolucion
struct Letrero { bool activo = false, resolver = false; float t = 0, dur = 0, retraso = 0; int numero = 0; std::vector<uint32_t> codigos; } B;
irr::gui::CGUITTFont* fLetrero = nullptr;
irr::gui::CGUITTFont* fNumero = nullptr;
float fuentesLetreroH = 0;
void FuentesLetrero() {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	if(fLetrero && std::fabs(H - fuentesLetreroH) < 1)
		return;
	fuentesLetreroH = H;
	const wchar_t* f = BuscarFuenteSistema(EstiloFuente::BLACK_ITALIC);
	fLetrero = Fuente(f, H * 0.105f);
	fNumero = Fuente(f, H * 0.15f);
}

void Registrar(ClientCard* pcard, int tipo, int frames, float alto) {
	const float ms = frames * 1000.f / 60.f;
	for(auto it = viajes.begin(); it != viajes.end();)
		it = it->carta == pcard ? viajes.erase(it) : it + 1;
	Viaje v{};
	v.carta = pcard;
	v.tipo = tipo;
	v.t = 0;
	v.dur = ms;
	v.destino = pcard->curPos + pcard->dPos * (float)pcard->aniFrame;
	viajes.push_back(v);
	if(alto > 0) {
		arcos[pcard] = ms;
		alturas[pcard] = alto;
	} else {
		arcos.erase(pcard);
		alturas.erase(pcard);
	}
}

void Efecto(int tipo, irr::core::vector3df pos, float dur, SColor col) {
	efectos.push_back({ tipo, pos, 0, dur, col });
}

// aro aplanado (como si estuviera tirado sobre la mesa)
void AroPlano(irr::video::ITexture* t, vector2df c, float r, SColor col, float giro = 0) {
	QuadRotado(t, c, r * 2, r * 1.25f, giro, col, true);
}

void DibujarFx(const Fx& f) {
	const float H = (float)mainGame->driver->getScreenSize().Height;
	const vector2df c = Pantalla(f.pos);
	const float p = clamp01(f.t / f.dur);
	switch(f.tipo) {
	case FX_REMOLINO: {
		// portal que se abre y se traga la carta: aros que giran y chispas en espiral
		const float r = H * 0.075f;
		const float a = p < 0.15f ? p / 0.15f : 1 - (p - 0.15f) / 0.85f;
		AroPlano(tAro, c, r * (0.5f + 1.1f * easeOutCubic(p)), escala(f.col, a));
		AroPlano(tAnillo, c, r * (0.35f + 0.6f * easeOutCubic(clamp01(p * 1.6f))), escala(f.col, a * 0.9f), p * 3.f);
		for(int k = 0; k < 10; ++k) {
			const float ang = k * irr::core::PI * 0.2f + p * 7.f;
			const float rad = r * (1.25f - 0.95f * easeOutCubic(p));
			const vector2df q(c.X + std::cos(ang) * rad, c.Y + std::sin(ang) * rad * 0.62f);
			QuadRotado(tBrillo, q, r * 0.55f, r * 0.09f, ang + irr::core::PI * 0.5f, escala(f.col, a), true);
		}
		Brillo(c, r * 2.6f * (1 - p * 0.4f), escala(f.col, 0.55f * a));
		Brillo(c, r * 0.9f, escala(SColor(255, 255, 255, 255), 0.5f * a));
		break;
	}
	case FX_DESTELLO: {
		const float a = 1 - p;
		Brillo(c, H * (0.1f + 0.14f * easeOutCubic(p)), escala(f.col, a));
		Brillo(c, H * 0.05f, escala(SColor(255, 255, 255, 255), a));
		break;
	}
	case FX_ARO: {
		const float a = 1 - p;
		AroPlano(tAnillo, c, H * (0.04f + 0.12f * easeOutCubic(p)), escala(f.col, a));
		Brillo(c, H * 0.16f, escala(f.col, 0.5f * a));
		break;
	}
	}
}

SColor ColorViaje(int tipo) {
	switch(tipo) {
	case V_CEMENTERIO: return SColor(255, 90, 175, 255);
	case V_DESTIERRO: return SColor(255, 190, 120, 255);
	case V_VOLTEO: return SColor(255, 255, 200, 90);
	case V_COLOCAR: return SColor(255, 120, 110, 170);
	case V_CONTROL: return SColor(255, 70, 150, 255);
	case V_MATERIAL: return SColor(255, 190, 110, 255);
	case V_ROBO: return SColor(255, 255, 210, 110);
	case V_CAMPO: return SColor(255, 255, 205, 90);
	default: return SColor(255, 215, 235, 255);
	}
}

void DibujarViaje(Viaje& v, float dt) {
	if(v.tipo == V_GIRO || rotas.count(v.carta))
		return;
	vector2df q[4];
	if(!EsquinasCampo(v.carta, q))
		return;
	const vector2df m = Centro(q);
	const float p = clamp01(v.t / v.dur);
	const float a = std::min(1.f, p * 5) * std::min(1.f, (1 - p) * 4 + 0.15f);
	const SColor col = ColorViaje(v.tipo);
	const float alto = std::fabs(q[2].Y - q[0].Y) + std::fabs(q[1].X - q[0].X) * 0.5f + 1;
	// rastro de luz (mano, robo, cementerio)
	v.rt += dt;
	if(v.rt > 18) {
		v.rt = 0;
		for(int i = 9; i > 0; --i)
			v.rastro[i] = v.rastro[i - 1];
		v.rastro[0] = m;
		v.nr = std::min(v.nr + 1, 10);
	}
	if(v.tipo != V_VOLTEO)
		for(int i = 1; i < v.nr; ++i)
			Brillo(v.rastro[i], alto * (0.55f - i * 0.04f), escala(col, a * (0.32f - i * 0.03f)));
	if(v.tipo == V_VOLTEO) {
		// luz dorada sobre la zona mientras gira (como en el video)
		vector2df o[4];
		for(int k = 0; k < 4; ++k)
			o[k] = m + (q[k] - m) * 1.12f;
		const float b = std::sin(irr::core::PI * p);
		Quad(tAura, o, escala(col, 0.9f * b + 0.1f), true);
		Brillo(m, alto * 1.8f, escala(col, 0.45f * b));
		return;
	}
	if(v.tipo == V_ROBO && v.carta->controler == 0) {
		// al voltearse en el aire: destello blanco y una estrellita sobre la carta
		const float f = clamp01((p - 0.45f) / 0.35f);
		if(f > 0 && f < 1) {
			const float b = std::sin(f * irr::core::PI);
			Brillo(m, alto * 2.4f * (0.6f + 0.4f * b), escala(SColor(255, 255, 255, 255), 0.85f * b));
			for(int k = 0; k < 2; ++k)
				QuadRotado(tBrillo, m, alto * 0.09f, alto * 1.5f * b, k * irr::core::PI / 2 + f * 0.6f, escala(SColor(255, 255, 250, 230), b), true);
		}
	}
	// contorno de luz blanca alrededor de la carta que viaja
	vector2df o[4];
	for(int k = 0; k < 4; ++k)
		o[k] = m + (q[k] - m) * 1.2f;
	Quad(tAura, o, escala(col, 0.85f * a), true);
}

void Llegada(const Viaje& v) {
	switch(v.tipo) {
	case V_CEMENTERIO: Efecto(FX_REMOLINO, v.destino, 650, SColor(255, 80, 170, 255)); break;
	case V_DESTIERRO: Efecto(FX_REMOLINO, v.destino, 650, SColor(255, 185, 110, 255)); break;
	case V_MANO: Efecto(FX_DESTELLO, v.destino, 350, SColor(255, 200, 225, 255)); break;
	case V_MAZO: Efecto(FX_DESTELLO, v.destino, 400, SColor(255, 150, 200, 255)); break;
	case V_VOLTEO:
		Efecto(FX_ARO, v.destino, 500, SColor(255, 255, 215, 120));
		Efecto(FX_DESTELLO, v.destino, 300, SColor(255, 255, 230, 160));
		break;
	case V_ROBO:
		if(v.carta->controler == 0)
			Efecto(FX_DESTELLO, v.destino, 300, SColor(255, 255, 235, 170));
		break;
	case V_COLOCAR:
		// colocar boca abajo: discreto, un aro suave y poco brillo
		Efecto(FX_ARO, v.destino, 420, SColor(255, 120, 115, 170));
		break;
	case V_CONTROL:
		Efecto(FX_ARO, v.destino, 600, SColor(255, 60, 150, 255));
		Efecto(FX_DESTELLO, v.destino, 380, SColor(255, 110, 180, 255));
		Objetivo(const_cast<ClientCard*>(v.carta));
		break;
	case V_MATERIAL:
		Efecto(FX_REMOLINO, v.destino, 520, SColor(255, 170, 90, 255));
		break;
	case V_CAMPO:
		// llega boca arriba al campo (magia, trampa, carta de campo o invocacion pequena)
		Efecto(FX_ARO, v.destino, 520, SColor(255, 255, 205, 90));
		Efecto(FX_DESTELLO, v.destino, 320, SColor(255, 255, 235, 170));
		break;
	default: break;
	}
}

void DibujarCarga(float dt) {
	if(!K.carta)
		return;
	K.t += dt;
	if(K.t >= K.dur) {
		K.carta = nullptr;
		return;
	}
	if(K.carta)
		return; // el brillo viejo ya no se dibuja: ahora salen las areas magicas
	vector2df q[4];
	if(!EsquinasCampo(K.carta, q))
		return;
	const vector2df m = Centro(q);
	const float p = K.t / K.dur;
	const float alto = std::fabs(q[2].Y - q[0].Y) + std::fabs(q[1].X - q[0].X) * 0.5f + 1;
	const float a = std::min(1.f, p * 6) * std::min(1.f, (1 - p) * 3);
	const float pulso = 0.75f + 0.25f * std::sin(K.t / 55.f);
	vector2df o[4], o2[4];
	for(int k = 0; k < 4; ++k) {
		o[k] = m + (q[k] - m) * (1.12f + 0.1f * p);
		o2[k] = m + (q[k] - m) * (1.5f + 0.3f * p);
	}
	Quad(tAura, o, escala(K.col, a * pulso), true);
	Quad(tAura, o2, escala(K.col, a * 0.45f * pulso), true);
	Brillo(m, alto * 2.f, escala(K.col, 0.3f * a));
	// carta encendida por dentro
	Quad(tBlanco, q, escala(SColor(255, 120, 160, 220), 0.35f * a * pulso), true);
	// chispas que suben
	for(int k = 0; k < 10; ++k) {
		const float s = std::fmod(k * 0.618f * 7.1f, 1.f);
		const float f = std::fmod(K.t / 650.f + s, 1.f);
		const vector2df pos(m.X + (s - 0.5f) * alto * 0.75f, m.Y + alto * 0.45f - f * alto * 1.1f);
		Brillo(pos, alto * 0.11f, escala(K.col, a * std::sin(f * irr::core::PI)));
	}
}

void DibujarLetrero(float dt) {
	if(!B.activo)
		return;
	B.t += dt;
	if(B.t < 0)
		return;
	if(B.t >= B.dur) {
		B.activo = false;
		return;
	}
	FuentesLetrero();
	const auto sz = mainGame->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float t = B.t;
	const float ent = easeOutCubic(clamp01(t / 300.f));
	const float sal = clamp01((t - (B.dur - 320.f)) / 320.f);
	const float vis = ent * (1 - sal);
	// velo oscuro para que resalte
	{
		const vector2df a[4] = { { 0, H * 0.2f }, { W, H * 0.2f }, { 0, H * 0.5f }, { W, H * 0.5f } };
		const SColor ca[4] = { SColor(0, 0, 0, 0), SColor(0, 0, 0, 0), escala(SColor(150, 0, 0, 0), vis), escala(SColor(150, 0, 0, 0), vis) };
		Quad4(tBlanco, a, ca, false);
		const vector2df b[4] = { { 0, H * 0.5f }, { W, H * 0.5f }, { 0, H * 0.8f }, { W, H * 0.8f } };
		const SColor cb[4] = { escala(SColor(150, 0, 0, 0), vis), escala(SColor(150, 0, 0, 0), vis), SColor(0, 0, 0, 0), SColor(0, 0, 0, 0) };
		Quad4(tBlanco, b, cb, false);
	}
	const SColor luz = B.resolver ? SColor(255, 255, 150, 40) : SColor(255, 255, 225, 120);
	// cartas de la cadena, inclinadas y apiladas
	const float ch = H * 0.40f, cw = ch * CARD_IMG_WIDTH_F / CARD_IMG_HEIGHT_F;
	const vector2df base(W * 0.33f - (1 - ent) * W * 0.18f - sal * W * 0.06f, H * 0.5f);
	const int n = (int)B.codigos.size();
	const int desde = std::max(0, n - 3);
	for(int i = desde; i < n; ++i) {
		const int d = n - 1 - i;
		const vector2df pos(base.X - d * cw * 0.28f, base.Y - d * ch * 0.07f);
		const float ang = -0.2f + d * 0.06f;
		const float al = vis * (1 - d * 0.28f);
		if(d == 0) {
			QuadRotado(tAura, pos, cw * 1.35f, ch * 1.28f, ang, escala(luz, al * (0.7f + 0.3f * std::sin(t / 70.f))), true);
		}
		auto tex = mainGame->imageManager.GetTextureCard(B.codigos[i], imgType::ART);
		if(tex)
			QuadRotado(tex, pos, cw, ch, ang, SColor((irr::u32)(255 * al), d ? 170 : 255, d ? 170 : 255, d ? 180 : 255), false);
		// reflejo que cruza la carta del frente
		if(d == 0) {
			const float b = clamp01((t - 200.f) / 450.f);
			if(b > 0 && b < 1) {
				const vector2df rp(pos.X + (b - 0.5f) * cw * 1.2f, pos.Y);
				QuadRotado(tBrillo, rp, cw * 0.35f, ch * 1.1f, ang + 0.35f, escala(SColor(255, 255, 255, 255), 0.55f * al * std::sin(b * irr::core::PI)), true);
			}
		}
	}
	// numero del eslabon, grande y brillante abajo a la izquierda de la carta
	if(fNumero) {
		const std::wstring num = std::to_wstring(B.numero);
		const float e = easeOutBack(clamp01((t - 120.f) / 300.f));
		const int nw = AnchoTexto(fNumero, num);
		const float nh = H * 0.17f;
		const vector2df np(base.X - cw * 0.55f, base.Y + ch * 0.3f);
		const irr::core::recti rn((int)(np.X - nw / 2.f), (int)(np.Y - nh / 2), (int)(np.X + nw / 2.f + 4), (int)(np.Y + nh / 2));
		const float al = vis * clamp01(e);
		Brillo(np, nh * 1.6f, escala(luz, 0.55f * al));
		const SColor cn = escala(luz, al);
		for(int k = 0; k < 8; ++k) {
			const float an = k * irr::core::PI / 4;
			const irr::core::vector2di off((int)(std::cos(an) * 3), (int)(std::sin(an) * 3));
			fNumero->drawustring(irr::core::ustring(num.c_str()), rn + off, SColor((irr::u32)(cn.getAlpha() * 0.6f), cn.getRed(), cn.getGreen(), cn.getBlue()), false, true);
		}
		fNumero->drawustring(irr::core::ustring(num.c_str()), rn, SColor((irr::u32)(255 * al), 255, 255, 255), false, true);
	}
	// letras que llegan volando desordenadas y se acomodan
	if(fLetrero) {
		const std::wstring palabra = B.resolver ? L"RESOLVE" : L"CHAIN";
		std::vector<int> anchos;
		int total = 0;
		for(wchar_t ch2 : palabra) {
			anchos.push_back(AnchoTexto(fLetrero, std::wstring(1, ch2)));
			total += anchos.back();
		}
		const float lh = H * 0.13f;
		float x = W * 0.6f - total / 2.f;
		const float y = H * 0.46f;
		// raya de luz detras de la palabra
		{
			const float r = easeOutCubic(clamp01((t - 150.f) / 350.f));
			const float x0 = W * 0.6f - (total * 0.75f) * r, x1 = W * 0.6f + (total * 0.75f) * r;
			const vector2df a[4] = { { x0, y + lh * 0.48f }, { x1, y + lh * 0.48f }, { x0, y + lh * 0.52f }, { x1, y + lh * 0.52f } };
			Quad(tBrillo, a, escala(luz, 0.8f * vis), true);
		}
		for(size_t i = 0; i < palabra.size(); ++i) {
			const float li = clamp01((t - i * 45.f) / 280.f);
			const float e = easeOutCubic(li);
			const float dx = (float)((int)((i * 37 + 11) % 9) - 4) * W * 0.035f;
			const float dy = (float)((int)((i * 53 + 7) % 7) - 3) * H * 0.07f;
			const float salida = easeInCubic(sal);
			const float px = x + dx * (1 - e) + salida * W * 0.04f * (float)(i + 1);
			const float py = y + dy * (1 - e) - salida * dy * 0.6f;
			const float al = li * (1 - sal);
			const irr::core::recti r((int)px, (int)py, (int)(px + anchos[i] + 4), (int)(py + lh));
			if(li < 1)
				Brillo(vector2df(px + anchos[i] / 2.f, py + lh / 2), lh * 1.2f, escala(luz, 0.6f * (1 - li)));
			const std::wstring s(1, palabra[i]);
			fLetrero->drawustring(irr::core::ustring(s.c_str()), r + irr::core::vector2di(3, 4), SColor((irr::u32)(200 * al), 0, 0, 0), false, true);
			fLetrero->drawustring(irr::core::ustring(s.c_str()), r + irr::core::vector2di(0, -2), SColor((irr::u32)(160 * al), luz.getRed(), luz.getGreen(), luz.getBlue()), false, true);
			fLetrero->drawustring(irr::core::ustring(s.c_str()), r, SColor((irr::u32)(255 * al), 236, 240, 248), false, true);
			x += anchos[i];
		}
	}
}

// ---------------------------------------------------------------------------
// Barra de botones redondos (abajo a la derecha)
struct BotonB {
	irr::gui::IGUIElement* el;
	int tab;      // >= 0: abre esa pestana del panel de EDOPro
	int celda;    // icono del atlas
	std::wstring ayuda;
	bool presionado;
	irr::core::recti r;
	float cx, cy, d;
};
std::vector<BotonB> barra;
constexpr int TAB_MUSICA = 99, TAB_FONDO = 98;
bool musica_abierta = false, musica_on = true, musica_tocando = false, musica_fallo = false;
int musica_arrastre = 0; // 1 mientras se arrastra la barra de volumen
irr::core::recti r_musica_boton, r_musica_barra, r_musica_panel, r_musica_sig;
bool musica_siguiente = false; // se pidio pasar a la otra cancion
int musica_indice = -1;
bool musica_apago_edopro = false; // se apago la musica de EDOPro para que no se encime
std::wstring musica_nombre;
int pestana = -1;  // pestana abierta (-1 ninguna)
int apretado = -1;
float hover_t[16] = {};
float pulso_t[16] = { -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999 };
float reloj_barra = 0;

void OcultarOriginal(irr::gui::IGUIElement* el) {
	if(!el)
		return;
	const auto r = el->getRelativePosition();
	if(r.UpperLeftCorner.X > -5000)
		el->setRelativePosition(r + irr::core::vector2di(-20000, 0));
}

void RestaurarOriginal(irr::gui::IGUIElement* el) {
	if(!el)
		return;
	const auto r = el->getRelativePosition();
	if(r.UpperLeftCorner.X < -5000)
		el->setRelativePosition(r + irr::core::vector2di(20000, 0));
}

void ArmarBarra() {
	auto g = mainGame;
	barra.clear();
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;
	const float s = H / 640.f, d = 26 * s, paso = 33 * s;
	// pestanas: registro, chat, ajustes (de izquierda a derecha)
	const int tabs[3] = { 1, 2, 3 }, celdas_tab[3] = { 33, 34, 35 };
	for(int k = 0; k < 3; ++k) {
		auto tab = g->wInfos->getTab(tabs[k]);
		if(!tab)
			continue;
		BotonB b{};
		b.el = tab;
		b.tab = tabs[k];
		b.celda = celdas_tab[k];
		b.ayuda = tab->getText();
		b.presionado = pestana == tabs[k];
		barra.push_back(b);
	}
	{
		BotonB b{};
		b.el = nullptr;
		b.tab = TAB_MUSICA;
		b.celda = 39;
		b.ayuda = L"M\u00fasica";
		b.presionado = musica_abierta;
		barra.push_back(b);
	}
	if(g->dInfo.isInDuel) {
		BotonB b{};
		b.el = nullptr;
		b.tab = TAB_FONDO;
		b.celda = 53;
		b.ayuda = L"Cambiar fondo";
		barra.push_back(b);
	}
	// acciones visibles en este momento
	std::vector<BotonB> acciones;
	auto acc = [&](irr::gui::IGUIButton* bt, int celda) {
		if(!bt || !bt->isTrulyVisible())
			return;
		BotonB b{};
		b.el = bt;
		b.tab = -1;
		b.celda = celda;
		b.ayuda = bt->getText();
		b.presionado = bt->isPushButton() && bt->isPressed();
		acciones.push_back(b);
	};
	acc(g->btnSpectatorSwap, 30); // espectador: cambiar de lado
	acc(g->btnChainIgnore, 36);
	acc(g->btnChainAlways, 37);
	acc(g->btnChainWhenAvail, 38);
	acc(g->btnReplayStart, 27);
	acc(g->btnReplayPause, 26);
	acc(g->btnReplayStep, 28);
	acc(g->btnReplayUndo, 29);
	acc(g->btnReplaySwap, 30);
	acc(g->btnReplayExit, 31);
	acc(g->btnRestartSingle, 50);
	acc(g->btnLeaveGame, g->dInfo.isReplay ? 31 : 32);
	// columna vertical abajo a la izquierda: pestanas abajo del todo, acciones encima;
	// si no caben 7 en la columna se abre otra a la derecha
	// 20 frecuencia de uso: salir (raro y peligroso) va de ultimo, separado de lo que se usa a cada rato
	std::stable_partition(acciones.begin(), acciones.end(), [&](const BotonB& b) { return b.el != g->btnLeaveGame && b.el != g->btnReplayExit; });
	BotonB salir{};
	bool hay_salir = false;
	if(!acciones.empty() && (acciones.back().el == g->btnLeaveGame || acciones.back().el == g->btnReplayExit)) {
		salir = acciones.back();
		acciones.pop_back();
		hay_salir = true;
	}
	barra.insert(barra.begin(), acciones.begin(), acciones.end());
	if(hay_salir)
		barra.push_back(salir);
	// columna en el borde derecho, centrada en vertical (la izquierda queda para el panel de la carta);
	// acciones arriba, pestanas abajo con un hueco entre los dos grupos
	const int n = (int)barra.size();
	int nacc = 0;
	for(auto& b : barra)
		if(b.tab < 0)
			++nacc;
	if(hay_salir)
		--nacc;
	const float hueco = nacc > 0 ? 10 * s : 0, hueco_salir = hay_salir ? 16 * s : 0;
	const float alto_col = (n - 1) * paso + hueco + hueco_salir;
	for(int i = 0; i < n; ++i) {
		auto& b = barra[i];
		b.cx = W - 20 * s;
		b.cy = H * 0.5f - alto_col / 2 + i * paso + (i >= nacc ? hueco : 0) + (hay_salir && i == n - 1 ? hueco_salir : 0);
		b.d = d;
		// la zona de clic es mas grande que el dibujo: llega hasta el borde de la pantalla y no deja huecos
		b.r = irr::core::recti((int)(b.cx - paso * 0.62f), (int)(b.cy - paso / 2), (int)W, (int)(b.cy + paso / 2));
	}
}

// ---------------------------------------------------------------------------
// Musica del duelo: suena lo que haya en sound/fino/musica; boton en la barra con encendido y volumen
void AplicarVolumen(int v) {
	v = std::max(0, std::min(100, v));
	gGameConfig->musicVolume = v;
	gSoundManager->SetMusicVolume(v / 100.0 * 0.5); // la musica viene mucho mas fuerte que los efectos
}

void MusicaTick() {
	if(!mainGame->dInfo.isInDuel)
		return;
	if(!musica_on) {
		if(musica_tocando) {
			gSoundManager->StopMusic();
			musica_tocando = false;
		}
		return;
	}
	if(musica_siguiente) {
		musica_siguiente = false;
		musica_fallo = false;
		if(musica_tocando)
			gSoundManager->StopMusic();
		musica_tocando = false;
	} else if(musica_fallo || (musica_tocando && gSoundManager->MusicIsPlaying()))
		return;
	// que la musica de EDOPro no se meta encima de la nuestra
	if(gGameConfig->enablemusic) {
		gGameConfig->enablemusic = false;
		gSoundManager->EnableMusic(false);
		musica_apago_edopro = true;
	}
	auto lista = Utils::FindFiles(EPRO_TEXT("./sound/fino/musica"), { EPRO_TEXT("mp3"), EPRO_TEXT("ogg"), EPRO_TEXT("wav"), EPRO_TEXT("flac") });
	if(lista.empty()) {
		musica_fallo = true;
		return;
	}
	// la primera al azar; despues, la siguiente de la lista (y si es una sola, se repite)
	if(musica_indice < 0)
		musica_indice = std::min((int)lista.size() - 1, (int)azar(0, (float)lista.size()));
	else
		musica_indice = (musica_indice + 1) % (int)lista.size();
	const auto& elegido = lista[musica_indice];
	musica_nombre = Utils::ToUnicodeIfNeeded(elegido);
	if(musica_nombre.size() > 4 && musica_nombre[musica_nombre.size() - 4] == L'.')
		musica_nombre.resize(musica_nombre.size() - 4);
	for(auto& ch : musica_nombre)
		if(ch == L'_' || ch == L'-')
			ch = L' ';
	if(!musica_nombre.empty())
		musica_nombre[0] = towupper(musica_nombre[0]);
	gSoundManager->SetMusicVolume(gGameConfig->musicVolume / 100.0 * 0.5);
	musica_tocando = gSoundManager->PlayMusicFile(Utils::ToUTF8IfNeeded(epro::format(EPRO_TEXT("./sound/fino/musica/{}"), elegido)), lista.size() == 1);
	if(!musica_tocando)
		musica_fallo = true;
}

void DibujarPanelMusica(float s) {
	r_musica_panel = r_musica_barra = r_musica_boton = r_musica_sig = irr::core::recti();
	if(!musica_abierta)
		return;
	const BotonB* bm = nullptr;
	for(auto& b : barra)
		if(b.tab == TAB_MUSICA)
			bm = &b;
	if(!bm)
		return;
	// dos filas: [encender] [siguiente] nombre de la cancion / barra de volumen
	const float x1 = bm->cx - bm->d * 0.8f, x0 = x1 - 230 * s, y0 = bm->cy - 27 * s, y1 = bm->cy + 27 * s;
	RectV(x0, y0, x1, y1, SColor(240, 36, 36, 39), SColor(240, 14, 14, 16));
	Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor(210, 215, 170, 60));
	r_musica_panel = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);
	const float fy = y0 + 15 * s, bd = 21 * s;
	float bx = x0 + 15 * s;
	r_musica_boton = irr::core::recti((int)(bx - bd / 2), (int)(fy - bd / 2), (int)(bx + bd / 2), (int)(fy + bd / 2));
	Icono(tDisco, bx, fy, bd, musica_on ? SColor(255, 215, 160, 40) : SColor(255, 70, 70, 75));
	IconoAtlas(musica_on ? 26 : 27, bx, fy, bd * 0.55f, SColor(255, 255, 250, 235));
	bx += 25 * s;
	r_musica_sig = irr::core::recti((int)(bx - bd / 2), (int)(fy - bd / 2), (int)(bx + bd / 2), (int)(fy + bd / 2));
	const bool sobre_sig = r_musica_sig.isPointInside(mainGame->device->getCursorControl()->getPosition());
	Icono(tDisco, bx, fy, bd, sobre_sig ? SColor(255, 235, 185, 60) : SColor(255, 60, 60, 66));
	IconoAtlas(28, bx, fy, bd * 0.55f, SColor(255, 255, 250, 235));
	if(fMini) {
		std::wstring nombre = musica_nombre.empty() ? L"Música" : musica_nombre;
		const int ancho = (int)(x1 - bx - 20 * s);
		while(nombre.size() > 3 && AnchoTexto(fMini, nombre) > ancho)
			nombre = nombre.substr(0, nombre.size() - 4) + L"…";
		Texto(fMini, nombre, irr::core::recti((int)(bx + 14 * s), (int)(fy - 9 * s), (int)(x1 - 6 * s), (int)(fy + 9 * s)), SColor(255, 255, 215, 110), false);
	}
	// barra de volumen
	const float by = y1 - 14 * s;
	const float tx0 = x0 + 12 * s, tx1 = x1 - 40 * s;
	r_musica_barra = irr::core::recti((int)(tx0 - 6), (int)(by - 9 * s), (int)(tx1 + 6), (int)(by + 9 * s));
	const float vol = clamp01(gGameConfig->musicVolume / 100.f);
	RectV(tx0, by - 2 * s, tx1, by + 2 * s, SColor(255, 75, 75, 80), SColor(255, 50, 50, 54));
	RectV(tx0, by - 2 * s, tx0 + (tx1 - tx0) * vol, by + 2 * s, SColor(255, 255, 215, 90), SColor(255, 215, 155, 35));
	Icono(tDisco, tx0 + (tx1 - tx0) * vol, by, 11 * s, SColor(255, 255, 228, 130));
	if(fMini)
		Texto(fMini, std::to_wstring((int)std::lround(vol * 100)) + L"%", irr::core::recti((int)(tx1 + 6), (int)(by - 9 * s), (int)x1, (int)(by + 9 * s)), SColor(255, 240, 240, 240), true);
}

bool ClicMusica(const irr::SEvent& ev) {
	if(!musica_abierta)
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	auto PonerDesde = [&](int x) {
		const float tx0 = r_musica_barra.UpperLeftCorner.X + 6.f, tx1 = r_musica_barra.LowerRightCorner.X - 6.f;
		AplicarVolumen((int)std::lround((x - tx0) / std::max(1.f, tx1 - tx0) * 100));
	};
	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(r_musica_boton.isPointInside(p)) {
			musica_on = !musica_on;
			musica_fallo = false;
			return true;
		}
		if(r_musica_sig.isPointInside(p)) {
			musica_siguiente = true;
			musica_on = true;
			return true;
		}
		if(r_musica_barra.isPointInside(p)) {
			musica_arrastre = 1;
			PonerDesde(p.X);
			return true;
		}
		return r_musica_panel.isPointInside(p);
	case irr::EMIE_MOUSE_MOVED:
		if(musica_arrastre) {
			PonerDesde(p.X);
			return true;
		}
		return false;
	case irr::EMIE_LMOUSE_LEFT_UP:
		if(musica_arrastre) {
			musica_arrastre = 0;
			return true;
		}
		return r_musica_panel.isPointInside(p);
	case irr::EMIE_MOUSE_WHEEL:
		if(r_musica_panel.isPointInside(p)) {
			AplicarVolumen(gGameConfig->musicVolume + (ev.MouseInput.Wheel > 0 ? 5 : -5));
			return true;
		}
		return false;
	default:
		return false;
	}
}

void DibujarBarra(float dt) {
	auto g = mainGame;
	reloj_barra += dt;
	ArmarBarra();
	if(barra.empty())
		return;
	const float H = (float)g->driver->getScreenSize().Height, s = H / 640.f;
	const auto raton = g->device->getCursorControl()->getPosition();
	const std::wstring* ayuda = nullptr;
	float ax = 0, ay = 0;
	for(size_t i = 0; i < barra.size(); ++i) {
		auto& b = barra[i];
		const bool encima = b.r.isPointInside(raton);
		float& ht = hover_t[std::min<size_t>(i, 15)];
		ht = clamp01(ht + (encima ? dt / 60.f : -dt / 160.f));
		// 10 al soltar: rebota (se infla y vuelve) y suelta un aro de luz
		const float tp = reloj_barra - pulso_t[std::min<size_t>(i, 15)];
		const float rebote = (tp >= 0 && tp < 360) ? std::sin(tp / 360.f * irr::core::PI * 2.f) * std::exp(-tp / 140.f) : 0;
		const float k = 1 + 0.12f * easeOutCubic(ht) - ((int)i == apretado && encima ? 0.14f : 0) + 0.2f * rebote;
		const float d = b.d * k, cx = b.cx, cy = b.cy;
		if(BotonAtlas(b.celda, cx, cy, d, easeOutCubic(ht), b.presionado)) {
		} else if(b.tab >= 0) {
			// pestanas: circulo azul brillante con aro violeta
			if(b.presionado)
				Brillo({ cx, cy }, d * 2.2f, SColor(255, 255, 190, 60));
			Icono(tDisco, cx, cy, d * 1.1f, SColor(255, 215, 165, 45));
			Icono(tDisco, cx, cy, d * 0.94f, b.presionado ? SColor(255, 200, 145, 25) : SColor(255, 42, 43, 47));
			Icono(tDisco, cx, cy + d * 0.12f, d * 0.7f, escala(SColor(255, 150, 150, 155), 0.18f), true);
			Icono(tDisco, cx, cy - d * 0.2f, d * 0.5f, escala(SColor(255, 255, 255, 255), 0.16f), true);
			IconoAtlas(b.celda, cx, cy, d * 0.52f, SColor(255, 255, 230, 160));
		} else {
			// acciones: circulo azul marino con aro blanco
			if(b.presionado)
				Brillo({ cx, cy }, d * 2.f, SColor(255, 255, 200, 90));
			Icono(tDisco, cx, cy, d * 1.08f, SColor(255, 160, 162, 168));
			Icono(tDisco, cx, cy, d * 0.9f, b.presionado ? SColor(255, 200, 145, 25) : SColor(255, 24, 24, 27));
			Icono(tDisco, cx, cy - d * 0.2f, d * 0.5f, escala(SColor(255, 255, 255, 255), 0.13f), true);
			IconoAtlas(b.celda, cx, cy, d * 0.5f, SColor(255, 240, 244, 252));
		}
		if(tp >= 0 && tp < 380) {
			const float q = tp / 380.f;
			Icono(tAnillo, cx, cy, d * (1.1f + 1.4f * easeOutCubic(q)), escala(SColor(255, 140, 200, 255), 0.9f * (1 - q)), true);
			Brillo({ cx, cy }, d * 2.4f, escala(SColor(255, 255, 255, 255), 0.5f * (1 - q) * (1 - q)));
		}
		if(encima && !b.ayuda.empty()) {
			ayuda = &b.ayuda;
			ax = cx - d * 0.5f - 8 * s;
			ay = cy;
		}
	}
	DibujarPanelMusica(s);
	if(ayuda && fMini && !musica_abierta) {
		const int w = AnchoTexto(fMini, *ayuda) + (int)(14 * s);
		const float h = 20 * s;
		const float x0 = ax - w, x1 = ax;
		RectV(x0, ay - h / 2, x1, ay + h / 2, SColor(235, 30, 30, 33), SColor(235, 14, 14, 16));
		Contorno(x0, ay - h / 2, x1 - 1, ay + h / 2 - 1, 1, SColor(170, 215, 170, 60));
		Texto(fMini, *ayuda, irr::core::recti((int)x0, (int)(ay - h / 2), (int)x1, (int)(ay + h / 2)), SColor(255, 240, 244, 252), true);
	}
}

void Pulsar(const BotonB& b) {
	auto g = mainGame;
	if(b.tab == TAB_MUSICA) {
		musica_abierta = !musica_abierta;
		return;
	}
	if(b.tab == TAB_FONDO) {
		CambiarFondo();
		return;
	}
	if(b.tab >= 0) {
		if(pestana == b.tab) {
			pestana = -1;
		} else {
			pestana = b.tab;
			g->wInfos->setActiveTab(b.tab);
		}
		return;
	}
	auto bt = static_cast<irr::gui::IGUIButton*>(b.el);
	if(bt->isPushButton())
		bt->setPressed(!bt->isPressed());
	irr::SEvent e{};
	e.EventType = irr::EET_GUI_EVENT;
	e.GUIEvent.Caller = bt;
	e.GUIEvent.Element = nullptr;
	e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
	g->device->postEventFromUser(e);
}

void AvanzarAnim(float dt) {
	for(auto it = efectos.begin(); it != efectos.end();) {
		it->t += dt;
		it = it->t >= it->dur ? efectos.erase(it) : it + 1;
	}
}
} // namespace

void ProbarBarra();
// ---- llamadas desde el hilo del duelo (con el candado tomado)

void Quemar(ClientCard* pcard, bool cara, irr::core::vector3df desde, irr::core::vector3df hasta);
float QuemaTotal();

int Viajar(ClientCard* pcard, uint32_t desde, uint32_t hasta, uint32_t razon, uint32_t pos_antes, bool control) {
	if(AnimOff() || !pcard)
		return 0;
	int tipo, frames;
	float alto;
	if(desde & LOCATION_OVERLAY) // material que se desprende: chispazo violeta donde estaba
		Efecto(FX_DESTELLO, pcard->curPos, 380, SColor(255, 190, 110, 255));
	const bool romper = (razon & REASON_DESTROY) && (desde & LOCATION_ONFIELD) && !(hasta & (LOCATION_ONFIELD | LOCATION_OVERLAY));
	if(hasta & LOCATION_OVERLAY) {
		tipo = V_MATERIAL;
		frames = 20;
		alto = 1.2f;
	} else if(control && (desde & LOCATION_ONFIELD) && (hasta & LOCATION_ONFIELD)) {
		tipo = V_CONTROL;
		frames = 34;
		alto = 3.f;
	} else if((hasta & LOCATION_ONFIELD) && (pcard->position & POS_FACEDOWN) && !(desde & LOCATION_ONFIELD)) {
		tipo = V_COLOCAR;
		frames = 18;
		alto = 0.9f;
	} else if(hasta & LOCATION_GRAVE) {
		tipo = V_CEMENTERIO;
		frames = 22;
		alto = (desde & LOCATION_DECK) ? 2.2f : 1.5f;
	} else if(hasta & LOCATION_REMOVED) {
		tipo = V_DESTIERRO;
		frames = 22;
		alto = 1.5f;
	} else if(hasta & LOCATION_HAND) {
		tipo = V_MANO;
		frames = 24;
		alto = 1.8f;
	} else if(hasta & (LOCATION_DECK | LOCATION_EXTRA)) {
		tipo = V_MAZO;
		frames = 20;
		alto = 1.4f;
	} else if(hasta & LOCATION_ONFIELD) {
		// boca arriba al campo. Invocacion grande: la carta viaja escondida y la trae la animacion
		// de invocacion (que viene justo despues); lo demas vuela en arco hasta su zona
		if((hasta & LOCATION_MZONE) && (razon & (REASON_SUMMON | REASON_SPSUMMON)) && InvocacionGrande(pcard->code, (razon & REASON_SPSUMMON) == 0)) {
			EsperarInvocacion(pcard);
			return 0;
		}
		tipo = V_CAMPO;
		frames = 22;
		alto = 1.6f;
	} else {
		return 0;
	}
	if(romper) {
		// la carta se quema donde estaba, los pedazos vuelan y una bola de fuego va al cementerio;
		// la carta de verdad viaja oculta y aparece cuando cae el fuego
		const irr::core::vector3df desde3 = pcard->curPos;
		rotas[pcard] = true;
		frames = AFrames(QuemaTotal());
		mainGame->dField.MoveCard(pcard, (float)frames);
		Registrar(pcard, tipo, frames, 0);
		Quemar(pcard, (pos_antes & POS_FACEUP) != 0, desde3, pcard->curPos + pcard->dPos * (float)pcard->aniFrame);
		return frames;
	}
	mainGame->dField.MoveCard(pcard, (float)frames);
	Registrar(pcard, tipo, frames, alto);
	return frames;
}

// la carta sube un poco mientras gira (la vuelta la pone EDOPro con dRot)
void Levantar(ClientCard* pcard, int frames, float alto) {
	if(AnimOff() || !pcard)
		return;
	Registrar(pcard, V_GIRO, frames, alto);
}

int Robar(ClientCard* pcard, bool primera) {
	if(AnimOff() || !pcard)
		return 0;
	const irr::core::vector3df mazo = pcard->curPos;
	const int frames = 26;
	mainGame->dField.MoveCard(pcard, (float)frames);
	Registrar(pcard, V_ROBO, frames, 1.9f);
	if(primera)
		Efecto(FX_DESTELLO, mazo, 380, SColor(255, 230, 240, 255));
	return 12; // la siguiente sale antes de que llegue esta (abanico)
}

int Voltear(ClientCard* pcard, uint32_t antes, uint32_t ahora) {
	if(AnimOff() || !pcard)
		return 0;
	const bool cara = ((antes & POS_FACEUP) != 0) != ((ahora & POS_FACEUP) != 0);
	const int frames = cara ? 28 : 16;
	mainGame->dField.MoveCard(pcard, (float)frames);
	Registrar(pcard, (cara && (ahora & POS_FACEUP)) ? V_VOLTEO : V_GIRO, frames, cara ? 1.6f : 0.5f);
	return frames;
}

int Activar(ClientCard* pcard, uint32_t code, int eslabon) {
	if(AnimOff() || !pcard)
		return 0;
	mainGame->showcard = 0;
	K = Carga{};
	K.carta = pcard;
	K.t = 0;
	K.dur = 750;
	K.col = SColor(255, 110, 190, 255);
	if(const auto* cd = gDataManager->GetCardData(code)) {
		if(cd->type & TYPE_TRAP)
			K.col = SColor(255, 230, 120, 255);
		else if(cd->type & TYPE_MONSTER)
			K.col = SColor(255, 255, 175, 80);
	}
	if(eslabon < 2)
		return AFrames(K.dur);
	B = Letrero{};
	B.activo = true;
	B.resolver = false;
	B.numero = eslabon;
	B.t = -450.f; // empieza cuando la carta ya brillo
	B.dur = 1350;
	for(const auto& ch : mainGame->dField.chains)
		B.codigos.push_back(ch.code);
	B.codigos.push_back(code);
	return AFrames(450.f + B.dur);
}

int Resolver(int eslabon, int total) {
	if(AnimOff() || eslabon < 1 || eslabon > (int)mainGame->dField.chains.size())
		return 0;
	const auto& ch = mainGame->dField.chains[eslabon - 1];
	if(ch.chain_card && (ch.chain_card->location & (LOCATION_ONFIELD | LOCATION_HAND))) {
		K = Carga{};
		K.carta = ch.chain_card;
		K.dur = 600;
		AreaActivar(ch.chain_card, ch.code);
		K.col = SColor(255, 255, 210, 110);
	}
	if(total < 2)
		return AFrames(500);
	B = Letrero{};
	B.activo = true;
	B.resolver = true;
	B.numero = eslabon;
	B.t = 0;
	B.dur = 1250;
	for(int i = 0; i < eslabon; ++i)
		B.codigos.push_back(mainGame->dField.chains[i].code);
	return AFrames(B.dur);
}

// ---- llamadas desde el hilo de dibujo

void DibujarAnimCampo() {
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	if(!mainGame->dInfo.isInDuel) {
		viajes.clear();
		efectos.clear();
		rotas.clear();
		K.carta = nullptr;
		B.activo = false;
		ReiniciarExtras();
		return;
	}
	TexturasHUD();
	for(auto it = viajes.begin(); it != viajes.end();) {
		it->t += dt;
		if(it->t >= it->dur) {
			if(!rotas.erase(it->carta))
				Llegada(*it);
			arcos.erase(it->carta);
			alturas.erase(it->carta);
			it = viajes.erase(it);
			continue;
		}
		DibujarViaje(*it, dt);
		++it;
	}
	DibujarCarga(dt);
	AvanzarAnim(dt);
	for(const auto& f : efectos)
		DibujarFx(f);
	DibujarExtrasCampo(dt);
}

void DibujarMenus();
bool ClicMenus(const irr::SEvent& ev);
bool TeclaMenus(const irr::SEvent& ev);
bool ClicInspeccion(const irr::SEvent& ev);
bool ClicPeligros(const irr::SEvent& ev);
bool ClicManos(const irr::SEvent& ev);
void DibujarCartel(float dt);
void DibujarManos(float dt);
bool ClicBarraLista(const irr::SEvent& ev);
void DibujarAnim2D() {
	if(!mainGame->dInfo.isInDuel)
		return;
	const float dt = (float)std::min<uint32_t>(mainGame->delta_time, 50);
	DibujarBarra(dt);
	MusicaTick();
	ProbarBarra();
	DibujarLetrero(dt);
	DibujarExtras2D(dt);
	DibujarMenus();
}

// prueba (FINO_BARRA): pulsa solo los botones de la barra para revisar que respondan
void ProbarBarra() {
	static float t = 0;
	static int paso = 0;
	if(!_wgetenv(L"FINO_BARRA") || barra.empty())
		return;
	t += (float)std::min<uint32_t>(mainGame->delta_time, 50);
	const float marcas[4] = { 9000.f, 13000.f, 15000.f, 19000.f };
	if(paso >= 4 || t < marcas[paso])
		return;
	int tab_reg = -1, primera_acc = -1;
	for(size_t i = 0; i < barra.size(); ++i) {
		if(barra[i].tab == 1)
			tab_reg = (int)i;
		if(barra[i].tab < 0 && primera_acc < 0)
			primera_acc = (int)i;
	}
	if((paso == 0 || paso == 1) && tab_reg >= 0)
		Pulsar(barra[tab_reg]);
	if((paso == 2 || paso == 3) && primera_acc >= 0)
		Pulsar(barra[primera_acc]);
	++paso;
}

bool PestanaAbierta(bool duelo) {
	auto g = mainGame;
	if(!duelo) {
		pestana = -1;
		apretado = -1;
		RestaurarOriginal(g->wReplayControl);
		RestaurarOriginal(g->btnLeaveGame);
		RestaurarOriginal(g->btnSpectatorSwap);
		RestaurarOriginal(g->btnRestartSingle);
		RestaurarOriginal(g->btnChainIgnore);
		RestaurarOriginal(g->btnChainAlways);
		RestaurarOriginal(g->btnChainWhenAvail);
		return false;
	}
	OcultarOriginal(g->wReplayControl);
	OcultarOriginal(g->btnLeaveGame);
	OcultarOriginal(g->btnSpectatorSwap);
	OcultarOriginal(g->btnRestartSingle);
	OcultarOriginal(g->btnChainIgnore);
	OcultarOriginal(g->btnChainAlways);
	OcultarOriginal(g->btnChainWhenAvail);
	return pestana >= 0;
}

bool Barra(const irr::SEvent& ev) {
	if(ClicManos(ev))
		return true;
	if(mainGame->dInfo.isInDuel && ClicInspeccion(ev))
		return true;
	if(mainGame->dInfo.isInDuel && ClicPeligros(ev))
		return true;
	if(mainGame->dInfo.isInDuel && TeclaMenus(ev))
		return true;
	// 19 Jakob: como en otros juegos, Esc (o clic derecho fuera) cierra el panel abierto
	if(mainGame->dInfo.isInDuel && ev.EventType == irr::EET_KEY_INPUT_EVENT && ev.KeyInput.PressedDown && ev.KeyInput.Key == irr::KEY_ESCAPE && (musica_abierta || pestana >= 0)) {
		musica_abierta = false;
		pestana = -1;
		return true;
	}
	if(mainGame->dInfo.isInDuel && ev.EventType == irr::EET_MOUSE_INPUT_EVENT && ev.MouseInput.Event == irr::EMIE_RMOUSE_LEFT_UP && musica_abierta) {
		musica_abierta = false;
		return true;
	}
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT || !mainGame->dInfo.isInDuel)
		return false;
	if(PanelMouseEvento(ev))
		return true;
	if(ClicBarraLista(ev))
		return true;
	if(ClicMenus(ev))
		return true;
	if(ClicFases(ev))
		return true;
	if(ClicMusica(ev))
		return true;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	int idx = -1;
	for(size_t i = 0; i < barra.size(); ++i)
		if(barra[i].r.isPointInside(p))
			idx = (int)i;
	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(idx < 0)
			return false;
		apretado = idx;
		return true;
	case irr::EMIE_LMOUSE_LEFT_UP:
		if(apretado < 0)
			return false;
		{
			const int a = apretado;
			apretado = -1;
			if(a < (int)barra.size()) {
				irr::core::recti holgada = barra[a].r;
				holgada.UpperLeftCorner -= irr::core::vector2di(14, 14);
				holgada.LowerRightCorner += irr::core::vector2di(14, 14);
				if(a == idx || (idx < 0 && holgada.isPointInside(p))) {
					pulso_t[std::min(a, 15)] = reloj_barra;
					Pulsar(barra[a]);
				}
			}
		}
		return true;
	default:
		return false;
	}
}

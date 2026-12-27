#include "../fino_internal.h"
#include "utils.h"

namespace ygo {
namespace fino {

// ============================================================================
// Etapa 5.3 — Ajustes rapidos de duelo (drawer Glassmorphism a la derecha)
// Reutiliza los controles reales de tabSettings: cada interruptor/slider dispara
// el mismo evento GUI que EDOPro, asi la logica y la sincronizacion con gSettings
// siguen intactas.
// ============================================================================
namespace {

struct QSHit {
	irr::core::recti r;
	int kind = 0; // 0 interruptor, 1 slider, 2 todos los ajustes
	irr::gui::IGUICheckBox* chk = nullptr;
	irr::gui::IGUIScrollBar* scr = nullptr;
	bool music = false;
	irr::core::recti track;
};

struct QuickSettingsUI {
	bool open = false;
	float open_a = 0.f;
	irr::core::recti box_rect, close_rect;
	std::vector<QSHit> hits;
	irr::gui::IGUIScrollBar* drag_scr = nullptr;
	bool drag_music = false;
	irr::core::recti drag_track;
	std::unordered_map<const void*, float> anim;
} QS;

void AplicarSliderQS(irr::gui::IGUIScrollBar* scr, bool music, const irr::core::recti& track, int mx) {
	if(!scr || track.getWidth() <= 0)
		return;
	const float t = clamp01((float)(mx - track.UpperLeftCorner.X) / (float)track.getWidth());
	const int v = (int)std::lround(t * 100.f);
	if(scr->getPos() == v)
		return;
	scr->setPos(v);
	GUIUtils::TriggerEvent(mainGame->device, scr, irr::gui::EGET_SCROLL_BAR_CHANGED);
	// la musica de duelo Fino suena a la mitad de volumen (igual que su reproductor)
	if(music)
		gSoundManager->SetMusicVolume(v / 100.0 * 0.5);
}

void AbrirTodosLosAjustes() {
	auto g = mainGame;
	QS.open = false;
	if(!g->gSettings.window->isVisible())
		g->PopupElement(g->gSettings.window);
	g->env->setFocus(g->gSettings.window);
}

} // namespace

bool AjustesAbierto() {
	return QS.open;
}

void AlternarAjustesAbierto() {
	QS.open = !QS.open;
	QS.drag_scr = nullptr;
}

void CerrarAjustesDuelo() {
	QS.open = false;
	QS.drag_scr = nullptr;
}

void ReiniciarAjustesDuelo() {
	QS.open = false;
	QS.open_a = 0.f;
	QS.drag_scr = nullptr;
	QS.hits.clear();
}

void DibujarAjustesDuelo(float dt) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building) {
		QS.open_a = 0.f;
		return;
	}
	QS.open_a = clamp01(QS.open_a + (QS.open ? dt / 165.f : -dt / 145.f));
	if(QS.open_a < 0.01f) {
		QS.hits.clear();
		return;
	}
	FuentesHUD();
	FuentesPanel();
	auto* fBody = fMini ? fMini : fTexto;
	auto* fTitle = fPan ? fPan : fBody;
	if(!fBody)
		return;

	struct Item {
		int type; // 0 seccion, 1 interruptor, 2 slider
		std::wstring label;
		irr::gui::IGUICheckBox* chk = nullptr;
		irr::gui::IGUIScrollBar* scr = nullptr;
		bool music = false;
		SColor acc;
	};
	std::vector<Item> items;
	auto& ts = g->tabSettings;
	const SColor cOro(255, 244, 200, 82), cCian(255, 96, 204, 248), cVerde(255, 86, 208, 152), cVioleta(255, 176, 150, 248);
	auto Sec = [&](const wchar_t* t, SColor c) { items.push_back({ 0, t, nullptr, nullptr, false, c }); };
	auto Tog = [&](irr::gui::IGUICheckBox* c, const wchar_t* t, SColor a) { if(c) items.push_back({ 1, t, c, nullptr, false, a }); };
	auto Sld = [&](irr::gui::IGUIScrollBar* sc, const wchar_t* t, bool m, SColor a) { if(sc) items.push_back({ 2, t, nullptr, sc, m, a }); };
	Sec(Tr(L"Gameplay", L"Jugabilidad"), cOro);
	Tog(ts.chkQuickAnimation, Tr(L"Quick animations", L"Animaciones rápidas"), cOro);
	Tog(ts.chkAutoChainOrder, Tr(L"Auto chain order", L"Orden de cadena automático"), cOro);
	Tog(ts.chkNoChainDelay, Tr(L"Skip chain delay", L"Sin demora de cadena"), cOro);
	Tog(ts.chkHideChainButtons, Tr(L"Hide chain buttons", L"Ocultar botones de cadena"), cOro);
	Sec(Tr(L"View", L"Vista"), cCian);
	Tog(ts.chkTopdown, Tr(L"Top-down camera", L"Cámara cenital"), cCian);
	Sec(Tr(L"Chat", L"Chat"), cVerde);
	Tog(ts.chkIgnoreOpponents, Tr(L"Mute opponents", L"Silenciar rivales"), cVerde);
	Tog(ts.chkIgnoreSpectators, Tr(L"Mute spectators", L"Silenciar espectadores"), cVerde);
	Sec(Tr(L"Audio", L"Audio"), cVioleta);
	Tog(ts.chkEnableSound, Tr(L"Sound effects", L"Efectos de sonido"), cVioleta);
	Sld(ts.scrSoundVolume, Tr(L"Volume", L"Volumen"), false, cVioleta);
	Tog(ts.chkEnableMusic, Tr(L"Music", L"Música"), cVioleta);
	Sld(ts.scrMusicVolume, Tr(L"Volume", L"Volumen"), true, cVioleta);

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const float a = easeOutCubic(QS.open_a);
	const auto raton = g->device->getCursorControl()->getPosition();
	const bool modalAbierto = HayModalSobrePanelDuelo();

	const float hdrH = 34.f * s, secH = 22.f * s, togH = 27.f * s, sldH = 25.f * s, footH = 44.f * s, padX = 11.f * s;
	float total = hdrH + 6.f * s + footH;
	for(const auto& it : items)
		total += it.type == 0 ? secH : (it.type == 1 ? togH : sldH);
	const float dockLeft = DockIzquierda() > 10.f ? DockIzquierda() : (W - 40.f * s);
	const float dw = std::min(W * 0.30f, 262.f * s);
	const float x1 = dockLeft - 8.f * s + (1.f - a) * 28.f * s, x0 = x1 - dw;
	const float y0 = 56.f * s, y1 = std::min(y0 + total, H - 14.f * s);
	QS.box_rect = irr::core::recti((int)x0, (int)y0, (int)x1, (int)y1);
	QS.hits.clear();

	if(!PanelVidrio(x0, y0, x1, y1, SColor(186, 12, 16, 28), SColor(220, 7, 10, 19), SColor((irr::u32)(185 * a), 244, 200, 82), 12.f, a, 0.94f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(232 * a), 12, 16, 28), SColor((irr::u32)(242 * a), 7, 10, 19));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor((irr::u32)(185 * a), 244, 200, 82));
	}
	// cabecera
	const float hy1 = y0 + hdrH;
	RectH(x0 + 12.f * s, hy1, x1 - 12.f * s, hy1 + 1.f, SColor((irr::u32)(110 * a), 244, 200, 82), SColor((irr::u32)(22 * a), 244, 200, 82));
	IconoAtlas(35, x0 + 19.f * s, y0 + hdrH * 0.5f, 16.f * s, SColor((irr::u32)(245 * a), 246, 208, 96));
	Texto(fTitle, Tr(L"Quick Settings", L"Ajustes rápidos"),
		  irr::core::recti((int)(x0 + 32.f * s), (int)y0, (int)(x1 - 36.f * s), (int)hy1), SColor((irr::u32)(248 * a), 238, 244, 255), false, &QS.box_rect);
	QS.close_rect = irr::core::recti((int)(x1 - 30.f * s), (int)(y0 + 7.f * s), (int)(x1 - 10.f * s), (int)(hy1 - 7.f * s));
	const bool hovCls = !modalAbierto && QS.close_rect.isPointInside(raton);
	if(!PillSDF((float)QS.close_rect.UpperLeftCorner.X, (float)QS.close_rect.UpperLeftCorner.Y, (float)QS.close_rect.LowerRightCorner.X, (float)QS.close_rect.LowerRightCorner.Y,
				hovCls ? SColor(205, 198, 62, 76) : SColor(115, 24, 30, 46), hovCls ? SColor(220, 144, 38, 48) : SColor(135, 16, 20, 32),
				hovCls ? SColor(240, 250, 132, 142) : SColor(85, 134, 154, 188), 6.f * s, std::max(1.f, s), 0.30f, a))
		RectV((float)QS.close_rect.UpperLeftCorner.X, (float)QS.close_rect.UpperLeftCorner.Y, (float)QS.close_rect.LowerRightCorner.X, (float)QS.close_rect.LowerRightCorner.Y,
			  SColor((irr::u32)(140 * a), 24, 30, 46), SColor((irr::u32)(160 * a), 16, 20, 32));
	Texto(fBody, L"×", QS.close_rect, SColor((irr::u32)((hovCls ? 255 : 215) * a), 238, 242, 252), true);

	float y = hy1 + 6.f * s;
	for(const auto& it : items) {
		if(it.type == 0) {
			Texto(fBody, it.label, irr::core::recti((int)(x0 + padX), (int)y, (int)(x1 - padX), (int)(y + secH)),
				  SColor((irr::u32)(235 * a), it.acc.getRed(), it.acc.getGreen(), it.acc.getBlue()), false, &QS.box_rect);
			RectH(x0 + padX + (float)AnchoTexto(fBody, it.label) + 8.f * s, y + secH * 0.5f, x1 - padX, y + secH * 0.5f + 1.f,
				  SColor((irr::u32)(95 * a), it.acc.getRed(), it.acc.getGreen(), it.acc.getBlue()), SColor(0, it.acc.getRed(), it.acc.getGreen(), it.acc.getBlue()));
			y += secH;
		} else if(it.type == 1) {
			const irr::core::recti rr((int)(x0 + padX - 3.f * s), (int)(y + 1.f * s), (int)(x1 - padX + 3.f * s), (int)(y + togH - 1.f * s));
			const bool habil = it.chk->isEnabled();
			const bool hov = !modalAbierto && habil && rr.isPointInside(raton);
			const bool on = it.chk->isChecked();
			float& an = QS.anim[it.chk];
			an = clamp01(an + (on ? dt / 110.f : -dt / 110.f));
			const float k = easeOutCubic(an);
			if(hov && !PillSDF((float)rr.UpperLeftCorner.X, (float)rr.UpperLeftCorner.Y, (float)rr.LowerRightCorner.X, (float)rr.LowerRightCorner.Y,
							   SColor(140, 34, 42, 62), SColor(155, 22, 28, 44), SColor(70, 140, 160, 200), 7.f * s, std::max(1.f, s), 0.20f, a))
				RectV((float)rr.UpperLeftCorner.X, (float)rr.UpperLeftCorner.Y, (float)rr.LowerRightCorner.X, (float)rr.LowerRightCorner.Y, SColor((irr::u32)(120 * a), 34, 42, 62), SColor((irr::u32)(135 * a), 22, 28, 44));
			const float al = habil ? 1.f : 0.4f;
			Texto(fBody, it.label, irr::core::recti((int)(x0 + padX), (int)y, (int)(x1 - padX - 40.f * s), (int)(y + togH)),
				  SColor((irr::u32)((hov ? 255 : 220) * a * al), 232, 238, 250), false, &QS.box_rect);
			const float tw = 32.f * s, th = 16.f * s, tx1 = x1 - padX, tx0 = tx1 - tw, cy = y + togH * 0.5f;
			const SColor onT(255, it.acc.getRed(), it.acc.getGreen(), it.acc.getBlue());
			const SColor top((irr::u32)((60 + 170 * k) * a * al), (irr::u32)(40 + (onT.getRed() - 40) * k), (irr::u32)(46 + (onT.getGreen() - 46) * k), (irr::u32)(62 + (onT.getBlue() - 62) * k));
			if(!PillSDF(tx0, cy - th * 0.5f, tx1, cy + th * 0.5f, top, Oscuro(top, 0.75f), SColor((irr::u32)((90 + 140 * k) * a * al), onT.getRed(), onT.getGreen(), onT.getBlue()), th * 0.5f, std::max(1.f, s), 0.35f, 1.f))
				RectV(tx0, cy - th * 0.5f, tx1, cy + th * 0.5f, top, Oscuro(top, 0.75f));
			const float kx = tx0 + th * 0.5f + (tw - th) * k;
			Icono(tDisco, kx, cy, th * 0.78f, SColor((irr::u32)(255 * a * al), 250, 250, 252));
			QSHit h;
			h.r = rr;
			h.kind = 0;
			h.chk = habil ? it.chk : nullptr;
			QS.hits.push_back(h);
			y += togH;
		} else {
			const float lx1 = x0 + padX + 58.f * s, vx0 = x1 - padX - 30.f * s;
			Texto(fBody, it.label, irr::core::recti((int)(x0 + padX + 12.f * s), (int)y, (int)lx1, (int)(y + sldH)), SColor((irr::u32)(190 * a), 190, 202, 226), false, &QS.box_rect);
			const irr::core::recti track((int)(lx1 + 4.f * s), (int)y, (int)(vx0 - 6.f * s), (int)(y + sldH));
			const float by = y + sldH * 0.5f;
			const float v = clamp01(it.scr->getPos() / 100.f);
			const float tx0 = (float)track.UpperLeftCorner.X, tx1 = (float)track.LowerRightCorner.X, kx = tx0 + (tx1 - tx0) * v;
			if(!PillSDF(tx0, by - 2.5f * s, tx1, by + 2.5f * s, SColor((irr::u32)(150 * a), 56, 66, 88), SColor((irr::u32)(165 * a), 38, 44, 62), SColor((irr::u32)(75 * a), 140, 156, 190), 2.5f * s, 0.f, 0.f, 1.f))
				RectV(tx0, by - 2.f * s, tx1, by + 2.f * s, SColor((irr::u32)(200 * a), 60, 66, 84), SColor((irr::u32)(200 * a), 44, 48, 62));
			if(kx > tx0 + 2.f && !PillSDF(tx0, by - 2.5f * s, kx, by + 2.5f * s, SColor((irr::u32)(255 * a), it.acc.getRed(), it.acc.getGreen(), it.acc.getBlue()), Oscuro(it.acc, 0.7f), SColor(0, 0, 0, 0), 2.5f * s, 0.f, 0.4f, a))
				RectV(tx0, by - 2.f * s, kx, by + 2.f * s, it.acc, Oscuro(it.acc, 0.7f));
			Brillo({ kx, by }, 13.f * s, escala(it.acc, 0.35f * a));
			Icono(tDisco, kx, by, 11.f * s, SColor((irr::u32)(255 * a), 250, 246, 236));
			Texto(fBody, std::to_wstring(it.scr->getPos()) + L"%", irr::core::recti((int)(vx0), (int)y, (int)(x1 - padX + 2.f * s), (int)(y + sldH)), SColor((irr::u32)(225 * a), 226, 232, 246), true);
			QSHit h;
			h.r = irr::core::recti(track.UpperLeftCorner.X - 6, (int)y, track.LowerRightCorner.X + 6, (int)(y + sldH));
			h.kind = 1;
			h.scr = it.scr;
			h.music = it.music;
			h.track = track;
			QS.hits.push_back(h);
			y += sldH;
		}
	}
	// boton "Todos los ajustes"
	{
		const irr::core::recti br((int)(x0 + padX), (int)(y + 8.f * s), (int)(x1 - padX), (int)(y + footH - 6.f * s));
		const bool hov = !modalAbierto && br.isPointInside(raton);
		if(!PillSDF((float)br.UpperLeftCorner.X, (float)br.UpperLeftCorner.Y, (float)br.LowerRightCorner.X, (float)br.LowerRightCorner.Y,
					hov ? SColor(255, 248, 206, 98) : SColor(235, 226, 178, 66), hov ? SColor(255, 212, 162, 48) : SColor(235, 176, 126, 34), SColor(255, 255, 232, 160), 10.f * s, std::max(1.f, s), 0.55f, a))
			RectV((float)br.UpperLeftCorner.X, (float)br.UpperLeftCorner.Y, (float)br.LowerRightCorner.X, (float)br.LowerRightCorner.Y, SColor(235, 226, 178, 66), SColor(235, 176, 126, 34));
		Texto(fBody, Tr(L"All settings…", L"Todos los ajustes…"), br, SColor((irr::u32)(255 * a), 22, 17, 8), true);
		QSHit h;
		h.r = br;
		h.kind = 2;
		QS.hits.push_back(h);
	}
}

bool EventoAjustesDuelo(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g || !g->dInfo.isInDuel || g->is_building || !QS.open || QS.open_a < 0.05f)
		return false;
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;
	if(QS.drag_scr) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			QS.drag_scr = nullptr;
			return true;
		}
		AplicarSliderQS(QS.drag_scr, QS.drag_music, QS.drag_track, ev.MouseInput.X);
		return true;
	}
	if(HayModalSobrePanelDuelo())
		return false;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);
	if(!QS.box_rect.isPointInside(p))
		return false;
	g->dField.hovered_card = nullptr;
	if(ev.MouseInput.Event == irr::EMIE_RMOUSE_LEFT_UP) {
		CerrarAjustesDuelo();
		return true;
	}
	// Irrlicht emite PRESSED_DOWN y ademas DOUBLE_CLICK en el segundo clic rapido: solo cuenta PRESSED_DOWN
	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		if(QS.close_rect.isPointInside(p)) {
			if(!SonidoUltra("ui_cancel", 55.f)) SonidoMomento("boton_raton");
			CerrarAjustesDuelo();
			return true;
		}
		for(const auto& h : QS.hits) {
			if(!h.r.isPointInside(p))
				continue;
			if(h.kind == 0) {
				if(!SonidoUltra("ui_toggle", 45.f)) SonidoMomento("boton_raton");
			} else {
				if(!SonidoUltra("action_select", 45.f)) SonidoMomento("boton_raton");
			}
			if(h.kind == 0 && h.chk)
				GUIUtils::SetCheckbox(g->device, h.chk, !h.chk->isChecked());
			else if(h.kind == 1 && h.scr) {
				QS.drag_scr = h.scr;
				QS.drag_music = h.music;
				QS.drag_track = h.track;
				AplicarSliderQS(h.scr, h.music, h.track, p.X);
			} else if(h.kind == 2)
				AbrirTodosLosAjustes();
			return true;
		}
		return true;
	}
	return ev.MouseInput.Event != irr::EMIE_MOUSE_MOVED;
}

bool SobreAjustesDuelo(int x, int y) {
	if(!mainGame || !mainGame->dInfo.isInDuel || mainGame->is_building)
		return false;
	const irr::core::vector2di p(x, y);
	return QS.open && QS.open_a > 0.05f && QS.box_rect.isPointInside(p);
}

bool SobrePanelesDuelo(int x, int y) {
	return SobreLogDuelo(x, y) || SobreAjustesDuelo(x, y) || SobreChatDuelo(x, y);
}

} // namespace fino
} // namespace ygo

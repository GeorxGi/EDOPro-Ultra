#include "../fino_internal.h"
#include <array>
#include <functional>

namespace ygo {
namespace fino {

// fino_card_text.cpp: Resaltador bilingue (EN/ES) de palabras clave en descripciones de cartas
// con colores semanticos y tooltip explicativo Glassmorphism al pasar el raton.
// Alimenta los 3 lectores de cartas: Panel izquierdo de duelo, Carta de reaccion (wQuery) y Editor de Mazos.
namespace {

enum class KwCat : uint8_t {
	TIMING = 0,     // Velocidad / ritmo / frecuencia
	REMOVAL,        // Interrupcion / destruccion / destierro
	ACTION,         // Accion / costo / seleccion
	PROTECTION,     // Proteccion / inmunidad / combate especial
	SUMMON,         // Invocaciones y mecanicas de Extra Deck
	ZONE            // Zonas y estados clave
};

struct KwDef {
	KwCat cat;
	const wchar_t* titleEn;
	const wchar_t* titleEs;
	const wchar_t* descEn;
	const wchar_t* descEs;
};

struct KwPattern {
	std::wstring folded;      // patron en minusculas y sin tildes
	int kwId;
	bool caseSensitive;       // true para siglas cortas como "GY"
	bool rejectNonPrefix;     // true para "tuner"/"cantante" (evita resaltar "non-Tuner" / "no Cantante")
};

SColor ColorCategoria(KwCat cat) {
	switch(cat) {
	case KwCat::TIMING:     return SColor(255, 250, 214, 108); // Oro calido
	case KwCat::REMOVAL:    return SColor(255, 255, 134, 142); // Carmesi suave / coral
	case KwCat::ACTION:     return SColor(255, 118, 220, 255); // Cian luminoso
	case KwCat::PROTECTION: return SColor(255, 114, 236, 178); // Esmeralda menta
	case KwCat::SUMMON:     return SColor(255, 204, 166, 255); // Lavanda / violeta
	case KwCat::ZONE:       return SColor(255, 246, 188, 126); // Ambar suave
	}
	return SColor(255, 240, 242, 248);
}

const wchar_t* EtiquetaCategoria(KwCat cat) {
	switch(cat) {
	case KwCat::TIMING:     return Tr(L"Timing", L"Velocidad");
	case KwCat::REMOVAL:    return Tr(L"Disruption", L"Interrupción");
	case KwCat::ACTION:     return Tr(L"Action / Cost", L"Acción / Costo");
	case KwCat::PROTECTION: return Tr(L"Protection", L"Protección");
	case KwCat::SUMMON:     return Tr(L"Summon", L"Invocación");
	case KwCat::ZONE:       return Tr(L"Zone / State", L"Zona / Estado");
	}
	return L"";
}

// Glosario curado de terminos clave de Yu-Gi-Oh! (reglas reales, claras y bilingues EN/ES)
constexpr KwDef GLOSARIO[] = {
	// 0: Quick Effect
	{ KwCat::TIMING,
	  L"Quick Effect", L"Efecto Rápido",
	  L"Spell Speed 2 effect: can be activated during either player's turn and chained to other effects.",
	  L"Efecto de Velocidad 2: puedes activarlo en el turno de cualquier jugador y encadenarlo a otros efectos." },
	// 1: Once per turn
	{ KwCat::TIMING,
	  L"Once per turn", L"Una vez por turno",
	  L"Limits how often this effect can be used. If it names the card (\"this effect of X\"), the limit is shared across all copies.",
	  L"Limita cuántas veces puedes usar este efecto por turno. Si nombra la carta (\"este efecto de X\"), cuenta para todas sus copias." },
	// 2: FLIP
	{ KwCat::TIMING,
	  L"Flip Effect", L"Efecto de Volteo",
	  L"Triggers when this face-down monster is flipped face-up by Flip Summon, battle, or a card effect.",
	  L"Se activa cuando este monstruo boca abajo es volteado boca arriba por Invocación por Volteo, batalla o efecto." },
	// 3: Chain / Response
	{ KwCat::TIMING,
	  L"Chain", L"Cadena",
	  L"Effects stacked in response resolve in reverse order (LIFO): the last effect activated resolves first.",
	  L"Los efectos activados en respuesta se resuelven al revés: el último efecto de la Cadena es el primero en resolverse." },
	// 4: Negate
	{ KwCat::REMOVAL,
	  L"Negate", L"Negar",
	  L"Cancels a card's activation, effect, or summon. Any cost paid before the \";\" when activating is NOT refunded.",
	  L"Anula la activación, el efecto o la invocación de una carta. El costo pagado antes del \";\" al activar NO se devuelve." },
	// 5: Destroy
	{ KwCat::REMOVAL,
	  L"Destroy", L"Destruir",
	  L"Sends the card to the GY (or face-up to the Extra Deck for Pendulums). Blocked by \"cannot be destroyed\" protections.",
	  L"Manda la carta al Cementerio (o boca arriba al Deck Extra si es Péndulo). Se bloquea con \"no puede ser destruido\"." },
	// 6: Banish face-down
	{ KwCat::REMOVAL,
	  L"Banish face-down", L"Desterrar boca abajo",
	  L"Removes the card face-down: its name and type become hidden to the opponent and almost no effect can recover it.",
	  L"Retira la carta boca abajo: sus datos quedan ocultos para el rival y casi ningún efecto puede recuperarla ni usarla." },
	// 7: Banish
	{ KwCat::REMOVAL,
	  L"Banish", L"Desterrar",
	  L"Moves the card out of play to Banishment instead of the GY, bypassing most Graveyard triggers and recursion.",
	  L"Retira la carta hacia la zona de Desterrar en vez del Cementerio, evitando la mayoría de efectos de Cementerio." },
	// 8: Send to GY
	{ KwCat::REMOVAL,
	  L"Send to the GY", L"Mandar al Cementerio",
	  L"Sends directly to the GY WITHOUT destroying — bypasses \"cannot be destroyed\" protections!",
	  L"Envía directo al Cementerio SIN destruir: atraviesa protecciones de \"no puede ser destruido\"." },
	// 9: Return / Shuffle
	{ KwCat::REMOVAL,
	  L"Return to hand / Deck", L"Devolver a la mano / Deck",
	  L"Bounces or shuffles the card off the field without destroying it, bypassing destruction immunity and GY triggers.",
	  L"Devuelve o baraja la carta sin destruirla, esquivando inmunidad a destrucción y efectos al llegar al Cementerio." },
	// 10: Target
	{ KwCat::ACTION,
	  L"Target", L"Seleccionar",
	  L"Chosen immediately upon activation (before the opponent responds). Blocked by \"cannot be targeted\" protections.",
	  L"Se elige en el momento exacto de activar (antes de que el rival responda). No afecta a cartas que \"no pueden ser seleccionadas\"." },
	// 11: Tribute
	{ KwCat::ACTION,
	  L"Tribute", L"Sacrificar",
	  L"Sends a monster from the field (or hand if specified) to the GY as a Tribute — does NOT count as destroying.",
	  L"Envía un monstruo del campo (o mano si lo indica) al Cementerio como Sacrificio; NO cuenta como destruir." },
	// 12: Discard
	{ KwCat::ACTION,
	  L"Discard", L"Descartar",
	  L"Sends a card from the hand to the GY. Distinct from \"send from hand to the GY\" for cards that specifically require discarding.",
	  L"Envía una carta de la mano al Cementerio. Es distinto de \"mandar de la mano al Cementerio\" para efectos que piden descarte." },
	// 13: Detach
	{ KwCat::ACTION,
	  L"Detach", L"Desacoplar",
	  L"Sends an Xyz Material attached beneath an Xyz Monster to the GY, usually as a cost to activate its effect.",
	  L"Envía un Material Xyz acoplado bajo un Monstruo Xyz al Cementerio, normalmente como costo para activar su efecto." },
	// 14: Excavate
	{ KwCat::ACTION,
	  L"Excavate", L"Excavar",
	  L"Reveals cards from the top of the Deck to both players without counting as drawing, then applies the card's effect.",
	  L"Muestra cartas de la parte superior del Deck a ambos jugadores (no cuenta como robar) y luego aplica el efecto indicado." },
	// 15: Unaffected
	{ KwCat::PROTECTION,
	  L"Unaffected", L"Inafectado",
	  L"Completely ignores the listed card effects. Still vulnerable to battle, Tributes (like Kaijus), or player actions.",
	  L"Ignora por completo esos efectos. Aún puede caer en batalla, ser Sacrificado (ej. Kaiju) o retirado por acciones del jugador." },
	// 16: Cannot be targeted
	{ KwCat::PROTECTION,
	  L"Cannot be targeted", L"No puede ser seleccionado",
	  L"Immune to effects that say \"Target\". Effects that choose cards at resolution without targeting still work!",
	  L"Inmune a efectos que dicen \"Selecciona\" / \"Target\". ¡Los efectos que eligen sin seleccionar SÍ le afectan!" },
	// 17: Cannot be destroyed
	{ KwCat::PROTECTION,
	  L"Cannot be destroyed", L"No puede ser destruido",
	  L"Survives destruction effects and/or battle. Can still be removed by banishing, sending to the GY, tributing, or returning to hand.",
	  L"Resiste destrucción por efectos y/o batalla. Aún puede retirarse desterrando, mandando al Cementerio, sacrificando o devolviendo." },
	// 18: Piercing
	{ KwCat::PROTECTION,
	  L"Piercing Battle Damage", L"Daño de penetración",
	  L"When attacking a Defense Position monster whose DEF is lower than this monster's ATK, inflicts the difference as LP damage.",
	  L"Al atacar un monstruo en Posición de Defensa con menos DEF que el ATK de este monstruo, inflige la diferencia como daño." },
	// 19: Special Summon
	{ KwCat::SUMMON,
	  L"Special Summon", L"Invocación Especial",
	  L"Summon performed by a card effect or built-in procedure — does NOT use up your 1 Normal Summon per turn.",
	  L"Invocación mediante efecto o procedimiento propio: NO consume tu única Invocación Normal del turno." },
	// 20: Normal Summon
	{ KwCat::SUMMON,
	  L"Normal Summon", L"Invocación Normal",
	  L"Standard summon from hand (1 per turn in Main Phase). Level 5–6 requires 1 Tribute; Level 7+ requires 2 Tributes.",
	  L"Invocación estándar desde la mano (1 por turno en Main Phase). Nivel 5–6 pide 1 Sacrificio; Nivel 7+ pide 2 Sacrificios." },
	// 21: Flip Summon
	{ KwCat::SUMMON,
	  L"Flip Summon", L"Invocación por Volteo",
	  L"Manually flipping a face-down Defense monster into face-up Attack Position during your Main Phase (not the turn it was Set).",
	  L"Voltear manualmente un monstruo boca abajo a Ataque boca arriba en tu Main Phase (no en el turno en que fue Colocado)." },
	// 22: Fusion Summon
	{ KwCat::SUMMON,
	  L"Fusion Summon", L"Invocación por Fusión",
	  L"Special Summons a Fusion Monster from the Extra Deck using its listed Fusion Materials (usually via a Fusion Spell or effect).",
	  L"Invoca Especial un Monstruo de Fusión del Deck Extra usando sus Materiales de Fusión listados (normalmente con una Mágica/efecto)." },
	// 23: Synchro Summon
	{ KwCat::SUMMON,
	  L"Synchro Summon", L"Invocación por Sincronía",
	  L"Sends a Tuner + non-Tuner(s) on the field whose Levels add up exactly to the Synchro Monster's Level.",
	  L"Envía un Cantante + no Cantante(s) en el campo cuyos Niveles sumen exactamente el Nivel del Monstruo de Sincronía." },
	// 24: Xyz Summon
	{ KwCat::SUMMON,
	  L"Xyz Summon", L"Invocación Xyz",
	  L"Overlays monsters of the same Level as Xyz Materials underneath an Xyz Monster of that Rank from the Extra Deck.",
	  L"Superpone monstruos del mismo Nivel como Materiales Xyz debajo de un Monstruo Xyz de ese Rango del Deck Extra." },
	// 25: Link Summon
	{ KwCat::SUMMON,
	  L"Link Summon", L"Invocación por Enlace",
	  L"Sends monsters matching the Link Materials and Link Rating to an Extra Monster Zone or a zone a Link Arrow points to.",
	  L"Envía monstruos que cumplan los materiales y Rating de Enlace a una Zona de Monstruos Extra o una zona apuntada por flecha." },
	// 26: Ritual Summon
	{ KwCat::SUMMON,
	  L"Ritual Summon", L"Invocación por Ritual",
	  L"Special Summons a Ritual Monster (usually from hand) via a Ritual Spell/effect by Tributing monsters of the required Level.",
	  L"Invoca Especial un Monstruo de Ritual mediante una Mágica/efecto de Ritual Sacrificando monstruos con el Nivel pedido." },
	// 27: Pendulum Summon
	{ KwCat::SUMMON,
	  L"Pendulum Summon", L"Invocación por Péndulo",
	  L"Once per turn, simultaneously Special Summons monsters whose Levels lie strictly between your two Pendulum Scales.",
	  L"Una vez por turno, Invoca Especial a la vez monstruos cuyos Niveles estén estrictamente entre tus dos Escalas de Péndulo." },
	// 28: Token
	{ KwCat::SUMMON,
	  L"Token", L"Ficha",
	  L"A monster created by a card effect. Tokens cannot be flipped face-down, used as Xyz Material, or exist outside the field.",
	  L"Monstruo creado por un efecto. No puede ponerse boca abajo, ni usarse como Material Xyz, y desaparece al dejar el campo." },
	// 29: Tuner
	{ KwCat::SUMMON,
	  L"Tuner", L"Cantante",
	  L"Special monster sub-type required alongside non-Tuner monsters to perform a Synchro Summon.",
	  L"Subtipo especial de monstruo necesario junto a monstruos no Cantantes para realizar una Invocación por Sincronía." },
	// 30: GY / Graveyard
	{ KwCat::ZONE,
	  L"Graveyard (GY)", L"Cementerio",
	  L"Public pile where destroyed, tributed, discarded, or used cards go. Many modern cards activate effects from the GY.",
	  L"Zona pública donde van las cartas destruidas, sacrificadas, descartadas o usadas. Muchas cartas activan efectos desde aquí." },
	// 31: Extra Deck
	{ KwCat::ZONE,
	  L"Extra Deck", L"Deck Extra",
	  L"Holds Fusion, Synchro, Xyz, and Link Monsters (up to 15), plus face-up Pendulum Monsters sent from the field.",
	  L"Guarda Monstruos de Fusión, Sincronía, Xyz y Enlace (hasta 15), además de Péndulos boca arriba enviados desde el campo." },
	// 32: Face-down
	{ KwCat::ZONE,
	  L"Face-down", L"Boca abajo",
	  L"Hidden card state: continuous effects don't apply and effects can't check its name, type, or stats unless explicitly allowed.",
	  L"Carta oculta: sus efectos continuos no aplican y los efectos no pueden comprobar su nombre ni atributos salvo que lo indiquen." },
	// 33: Pendulum Effect header
	{ KwCat::ZONE,
	  L"Pendulum Effect", L"Efecto de Péndulo",
	  L"Active ONLY while this card is placed in one of your Pendulum Zones as a Spell Card.",
	  L"Solo aplica mientras esta carta esté colocada en una de tus Zonas de Péndulo como Carta Mágica." },
	// 34: Monster Effect header
	{ KwCat::ZONE,
	  L"Monster Effect", L"Efecto de Monstruo",
	  L"Active when this card is treated as a Monster (on the field, in the hand, GY, or banished).",
	  L"Aplica cuando esta carta actúa como Monstruo (en el campo, la mano, el Cementerio o desterrada)." }
};
constexpr int NUM_GLOSARIO = (int)(sizeof(GLOSARIO) / sizeof(GLOSARIO[0]));

// Normalizacion determinista sin depender del locale del sistema (ASCII + tildes/enye en espanol)
wchar_t FoldChar(wchar_t c) {
	if(c >= L'A' && c <= L'Z')
		return (wchar_t)(c - L'A' + L'a');
	switch(c) {
	case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C4: case 0x00C5:
	case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E4: case 0x00E5:
		return L'a';
	case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB:
	case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB:
		return L'e';
	case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF:
	case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF:
		return L'i';
	case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D6:
	case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F6:
		return L'o';
	case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC:
	case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC:
		return L'u';
	case 0x00D1: case 0x00F1:
		return L'n';
	case 0x00C7: case 0x00E7:
		return L'c';
	case 0x00A0:
		return L' ';
	default:
		return c;
	}
}

std::wstring FoldString(const wchar_t* s) {
	std::wstring out;
	if(!s) return out;
	for(; *s; ++s)
		out.push_back(FoldChar(*s));
	return out;
}

bool IsWordChar(wchar_t c) {
	if((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_')
		return true;
	if(c >= 0x00C0 && c <= 0x024F && c != 0x00D7 && c != 0x00F7)
		return true;
	return false;
}

struct PatternIndex {
	bool built = false;
	std::array<std::vector<KwPattern>, 128> buckets;
	std::vector<KwPattern> other;

	void Build() {
		if(built) return;
		built = true;
		auto Add = [&](int kwId, const wchar_t* pat, bool caseSens = false, bool rejectNon = false) {
			KwPattern p;
			p.folded = caseSens ? std::wstring(pat) : FoldString(pat);
			p.kwId = kwId;
			p.caseSensitive = caseSens;
			p.rejectNonPrefix = rejectNon;
			if(p.folded.empty())
				return;
			const wchar_t first = caseSens ? FoldChar(p.folded[0]) : p.folded[0];
			if(first >= 0 && first < 128)
				buckets[(size_t)first].push_back(std::move(p));
			else
				other.push_back(std::move(p));
		};

		// 0: Quick Effect
		Add(0, L"(Quick Effect)");
		Add(0, L"Quick Effect");
		Add(0, L"(Efecto Rápido)");
		Add(0, L"Efecto Rápido");
		Add(0, L"during either player's turn");
		Add(0, L"durante el turno de cualquier jugador");

		// 1: Once per turn
		Add(1, L"once per turn");
		Add(1, L"una vez por turno");

		// 2: FLIP
		Add(2, L"FLIP:");
		Add(2, L"VOLTEO:");
		Add(2, L"Flip effect");
		Add(2, L"efecto de Volteo");

		// 3: Chain
		Add(3, L"Chain Link");
		Add(3, L"eslabón de Cadena");
		Add(3, L"cannot be chained");
		Add(3, L"no puede ser encadenado");
		Add(3, L"no puede ser encadenada");

		// 4: Negate
		Add(4, L"negate the activation");
		Add(4, L"negate that activation");
		Add(4, L"negate the summon");
		Add(4, L"negate its effects");
		Add(4, L"negate the effects");
		Add(4, L"negate that effect");
		Add(4, L"negate");
		Add(4, L"negated");
		Add(4, L"niega la activación");
		Add(4, L"niega esa activación");
		Add(4, L"niega la invocación");
		Add(4, L"niega sus efectos");
		Add(4, L"niega los efectos");
		Add(4, L"niega ese efecto");
		Add(4, L"niega");
		Add(4, L"negar");
		Add(4, L"negado");
		Add(4, L"negada");
		Add(4, L"negados");
		Add(4, L"negadas");

		// 5: Destroy
		Add(5, L"destroy it");
		Add(5, L"destroy them");
		Add(5, L"destroy");
		Add(5, L"destroyed");
		Add(5, L"destruye");
		Add(5, L"destruir");
		Add(5, L"destrúyelo");
		Add(5, L"destrúyela");
		Add(5, L"destrúyelos");
		Add(5, L"destrúyelas");
		Add(5, L"destruido");
		Add(5, L"destruida");
		Add(5, L"destruidos");
		Add(5, L"destruidas");

		// 6: Banish face-down (siempre antes que Banish por longitud)
		Add(6, L"banish it face-down");
		Add(6, L"banish them face-down");
		Add(6, L"banished face-down");
		Add(6, L"banish face-down");
		Add(6, L"destierra boca abajo");
		Add(6, L"desterrar boca abajo");
		Add(6, L"desterrado boca abajo");
		Add(6, L"desterrada boca abajo");
		Add(6, L"desterrados boca abajo");
		Add(6, L"desterradas boca abajo");

		// 7: Banish
		Add(7, L"banishment");
		Add(7, L"banish");
		Add(7, L"banished");
		Add(7, L"destierra");
		Add(7, L"destiérralo");
		Add(7, L"destiérrala");
		Add(7, L"destiérralos");
		Add(7, L"destiérralas");
		Add(7, L"desterrar");
		Add(7, L"desterrado");
		Add(7, L"desterrada");
		Add(7, L"desterrados");
		Add(7, L"desterradas");

		// 8: Send to the GY
		Add(8, L"send it to the GY");
		Add(8, L"send them to the GY");
		Add(8, L"send to the GY");
		Add(8, L"sent to the GY");
		Add(8, L"send it to the Graveyard");
		Add(8, L"sent to the Graveyard");
		Add(8, L"manda al Cementerio");
		Add(8, L"mandar al Cementerio");
		Add(8, L"mandarlo al Cementerio");
		Add(8, L"mandarla al Cementerio");
		Add(8, L"mandado al Cementerio");
		Add(8, L"mandada al Cementerio");
		Add(8, L"enviado al Cementerio");
		Add(8, L"enviada al Cementerio");

		// 9: Return / Shuffle to hand / Deck
		Add(9, L"return it to the hand");
		Add(9, L"return them to the hand");
		Add(9, L"return to the hand");
		Add(9, L"returned to the hand");
		Add(9, L"shuffle it into the Deck");
		Add(9, L"shuffle them into the Deck");
		Add(9, L"shuffle into the Deck");
		Add(9, L"return it to the Deck");
		Add(9, L"return to the Deck");
		Add(9, L"devuelve a la mano");
		Add(9, L"devuélvelo a la mano");
		Add(9, L"devuélvela a la mano");
		Add(9, L"devuelto a la mano");
		Add(9, L"devuelta a la mano");
		Add(9, L"devuelve al Deck");
		Add(9, L"baraja al Deck");
		Add(9, L"barájalo al Deck");
		Add(9, L"barájala al Deck");

		// 10: Target
		Add(10, L"target");
		Add(10, L"targets");
		Add(10, L"targeted");
		Add(10, L"selecciona");
		Add(10, L"seleccionar");
		Add(10, L"seleccionado");
		Add(10, L"seleccionada");
		Add(10, L"seleccionados");
		Add(10, L"seleccionadas");

		// 11: Tribute
		Add(11, L"Tribute Summon");
		Add(11, L"Tribute Summoned");
		Add(11, L"Invocación por Sacrificio");
		Add(11, L"tribute");
		Add(11, L"tributed");
		Add(11, L"sacrifica");
		Add(11, L"sacrificar");
		Add(11, L"sacrificado");
		Add(11, L"sacrificada");
		Add(11, L"sacrificados");
		Add(11, L"sacrificadas");

		// 12: Discard
		Add(12, L"discard");
		Add(12, L"discarded");
		Add(12, L"descarta");
		Add(12, L"descartar");
		Add(12, L"descartado");
		Add(12, L"descartada");
		Add(12, L"descartados");
		Add(12, L"descartadas");

		// 13: Detach
		Add(13, L"detach");
		Add(13, L"detached");
		Add(13, L"desacopla");
		Add(13, L"desacoplar");
		Add(13, L"desacoplado");
		Add(13, L"desacoplada");

		// 14: Excavate
		Add(14, L"excavate");
		Add(14, L"excavated");
		Add(14, L"excava");
		Add(14, L"excavar");
		Add(14, L"excavado");
		Add(14, L"excavada");
		Add(14, L"excavados");
		Add(14, L"excavadas");

		// 15: Unaffected
		Add(15, L"unaffected by other cards' effects");
		Add(15, L"unaffected by activated effects");
		Add(15, L"unaffected by card effects");
		Add(15, L"unaffected by");
		Add(15, L"unaffected");
		Add(15, L"no es afectado por");
		Add(15, L"no es afectada por");
		Add(15, L"no son afectados por");
		Add(15, L"no son afectadas por");
		Add(15, L"no es afectado");
		Add(15, L"no es afectada");
		Add(15, L"no son afectados");
		Add(15, L"no son afectadas");
		Add(15, L"inafectado");

		// 16: Cannot be targeted (antes que target por longitud)
		Add(16, L"cannot be targeted by your opponent's card effects");
		Add(16, L"cannot be targeted by card effects");
		Add(16, L"cannot be targeted");
		Add(16, L"no puede ser seleccionado por efectos de cartas");
		Add(16, L"no puede ser seleccionada por efectos de cartas");
		Add(16, L"no puede ser seleccionado");
		Add(16, L"no puede ser seleccionada");
		Add(16, L"no pueden ser seleccionados");
		Add(16, L"no pueden ser seleccionadas");

		// 17: Cannot be destroyed (antes que destroy por longitud)
		Add(17, L"cannot be destroyed by battle or card effects");
		Add(17, L"cannot be destroyed by card effects");
		Add(17, L"cannot be destroyed by battle");
		Add(17, L"cannot be destroyed");
		Add(17, L"no puede ser destruido en batalla o por efectos de cartas");
		Add(17, L"no puede ser destruido por batalla o efectos de cartas");
		Add(17, L"no puede ser destruido por efectos de cartas");
		Add(17, L"no puede ser destruido en batalla");
		Add(17, L"no puede ser destruido por batalla");
		Add(17, L"no puede ser destruido");
		Add(17, L"no puede ser destruida");
		Add(17, L"no pueden ser destruidos");
		Add(17, L"no pueden ser destruidas");

		// 18: Piercing
		Add(18, L"inflict piercing battle damage");
		Add(18, L"piercing battle damage");
		Add(18, L"piercing");
		Add(18, L"daño de batalla de penetración");
		Add(18, L"daño de penetración");

		// 19: Special Summon
		Add(19, L"Special Summon");
		Add(19, L"Special Summoned");
		Add(19, L"Special Summons");
		Add(19, L"Special Summoning");
		Add(19, L"Invoca de Modo Especial");
		Add(19, L"Invocar de Modo Especial");
		Add(19, L"Invocación Especial");
		Add(19, L"Invocado de Modo Especial");
		Add(19, L"Invocada de Modo Especial");
		Add(19, L"Invocados de Modo Especial");
		Add(19, L"Invocadas de Modo Especial");
		Add(19, L"Invócalo de Modo Especial");
		Add(19, L"Invócala de Modo Especial");

		// 20: Normal Summon
		Add(20, L"Normal Summon");
		Add(20, L"Normal Summoned");
		Add(20, L"Normal Summons");
		Add(20, L"Invoca de Modo Normal");
		Add(20, L"Invocar de Modo Normal");
		Add(20, L"Invocación Normal");
		Add(20, L"Invocado de Modo Normal");
		Add(20, L"Invocada de Modo Normal");

		// 21: Flip Summon
		Add(21, L"Flip Summon");
		Add(21, L"Flip Summoned");
		Add(21, L"Invocación por Volteo");
		Add(21, L"Invocado por Volteo");
		Add(21, L"Invocada por Volteo");

		// 22: Fusion Summon
		Add(22, L"Fusion Summon");
		Add(22, L"Fusion Summoned");
		Add(22, L"Invocación por Fusión");
		Add(22, L"Invoca por Fusión");
		Add(22, L"Invocar por Fusión");
		Add(22, L"Invocado por Fusión");
		Add(22, L"Invocada por Fusión");

		// 23: Synchro Summon
		Add(23, L"Synchro Summon");
		Add(23, L"Synchro Summoned");
		Add(23, L"Invocación por Sincronía");
		Add(23, L"Invoca por Sincronía");
		Add(23, L"Invocar por Sincronía");
		Add(23, L"Invocado por Sincronía");
		Add(23, L"Invocada por Sincronía");

		// 24: Xyz Summon
		Add(24, L"Xyz Summon");
		Add(24, L"Xyz Summoned");
		Add(24, L"Invocación Xyz");
		Add(24, L"Invoca Xyz");
		Add(24, L"Invocar Xyz");
		Add(24, L"Invocado Xyz");
		Add(24, L"Invocada Xyz");

		// 25: Link Summon
		Add(25, L"Link Summon");
		Add(25, L"Link Summoned");
		Add(25, L"Invocación por Enlace");
		Add(25, L"Invoca por Enlace");
		Add(25, L"Invocar por Enlace");
		Add(25, L"Invocado por Enlace");
		Add(25, L"Invocada por Enlace");

		// 26: Ritual Summon
		Add(26, L"Ritual Summon");
		Add(26, L"Ritual Summoned");
		Add(26, L"Invocación por Ritual");
		Add(26, L"Invoca por Ritual");
		Add(26, L"Invocar por Ritual");
		Add(26, L"Invocado por Ritual");
		Add(26, L"Invocada por Ritual");

		// 27: Pendulum Summon
		Add(27, L"Pendulum Summon");
		Add(27, L"Pendulum Summoned");
		Add(27, L"Invocación por Péndulo");
		Add(27, L"Invoca por Péndulo");
		Add(27, L"Invocar por Péndulo");
		Add(27, L"Invocado por Péndulo");
		Add(27, L"Invocada por Péndulo");

		// 28: Token
		Add(28, L"Token");
		Add(28, L"Tokens");
		Add(28, L"Ficha");
		Add(28, L"Fichas");

		// 29: Tuner (sin disparar en "non-Tuner" ni "no Cantante")
		Add(29, L"Tuner", false, true);
		Add(29, L"Tuners", false, true);
		Add(29, L"Cantante", false, true);
		Add(29, L"Cantantes", false, true);

		// 30: GY / Graveyard
		Add(30, L"GY", true);
		Add(30, L"Graveyard");
		Add(30, L"Cementerio");

		// 31: Extra Deck
		Add(31, L"Extra Deck");
		Add(31, L"Deck Extra");

		// 32: Face-down
		Add(32, L"face-down");
		Add(32, L"boca abajo");

		// 33: Pendulum Effect header
		Add(33, L"[ Pendulum Effect ]");
		Add(33, L"[Pendulum Effect]");
		Add(33, L"[ Efecto de Péndulo ]");
		Add(33, L"[Efecto de Péndulo]");

		// 34: Monster Effect header
		Add(34, L"[ Monster Effect ]");
		Add(34, L"[Monster Effect]");
		Add(34, L"[ Efecto de Monstruo ]");
		Add(34, L"[Efecto de Monstruo]");

		// Ordenar cada cubeta por longitud descendente (longest-match-first garantizado)
		auto cmp = [](const KwPattern& a, const KwPattern& b) {
			return a.folded.size() > b.folded.size();
		};
		for(auto& b : buckets)
			std::sort(b.begin(), b.end(), cmp);
		std::sort(other.begin(), other.end(), cmp);
	}
};

PatternIndex gIdx;

struct CharTag {
	int kwId = -1;
	int matchGroup = -1;
};

void EtiquetarParrafo(const std::wstring& orig, std::vector<CharTag>& tags, int& nextGroup) {
	gIdx.Build();
	const size_t N = orig.size();
	tags.assign(N, CharTag{});
	if(N == 0)
		return;

	std::wstring folded;
	folded.reserve(N);
	for(wchar_t c : orig)
		folded.push_back(FoldChar(c));

	auto Coincide = [&](const KwPattern& p, size_t pos) -> bool {
		const size_t len = p.folded.size();
		if(pos + len > N)
			return false;
		if(p.caseSensitive) {
			if(orig.compare(pos, len, p.folded) != 0)
				return false;
		} else {
			if(folded.compare(pos, len, p.folded) != 0)
				return false;
		}
		// Limite de palabra a izquierda y derecha cuando el patron empieza/termina con caracter de palabra
		const wchar_t firstFold = p.caseSensitive ? FoldChar(p.folded.front()) : p.folded.front();
		const wchar_t lastFold = p.caseSensitive ? FoldChar(p.folded.back()) : p.folded.back();
		if(IsWordChar(firstFold) && pos > 0 && IsWordChar(folded[pos - 1]))
			return false;
		if(IsWordChar(lastFold) && pos + len < N && IsWordChar(folded[pos + len]))
			return false;
		if(p.rejectNonPrefix) {
			if(pos >= 4 && folded.compare(pos - 4, 4, L"non-") == 0)
				return false;
			if(pos >= 3 && folded.compare(pos - 3, 3, L"no ") == 0)
				return false;
			if(pos >= 3 && folded.compare(pos - 3, 3, L"no-") == 0)
				return false;
		}
		return true;
	};

	size_t i = 0;
	while(i < N) {
		const wchar_t fc = folded[i];
		const std::vector<KwPattern>& cand = (fc >= 0 && fc < 128) ? gIdx.buckets[(size_t)fc] : gIdx.other;
		bool matched = false;
		for(const auto& p : cand) {
			if(Coincide(p, i)) {
				const int grp = nextGroup++;
				for(size_t k = 0; k < p.folded.size(); ++k) {
					tags[i + k].kwId = p.kwId;
					tags[i + k].matchGroup = grp;
				}
				i += p.folded.size();
				matched = true;
				break;
			}
		}
		if(!matched)
			++i;
	}
}

void FinalizarLinea(
	irr::gui::CGUITTFont* font,
	const std::wstring& lineStr,
	const std::vector<CharTag>& lineTags,
	std::vector<RichCardLine>& outLines) {
	RichCardLine rl;
	const size_t n = lineStr.size();
	if(n == 0) {
		outLines.push_back(std::move(rl));
		return;
	}
	size_t i = 0;
	std::wstring prefix;
	prefix.reserve(n);
	int prevX = 0;
	while(i < n) {
		const CharTag t = lineTags[i];
		size_t j = i + 1;
		while(j < n && lineTags[j].kwId == t.kwId && lineTags[j].matchGroup == t.matchGroup)
			++j;
		RichCardSpan sp;
		sp.text = lineStr.substr(i, j - i);
		sp.kwId = t.kwId;
		sp.matchGroup = t.matchGroup;
		sp.xOff = prevX;
		prefix.append(sp.text);
		const int nextX = AnchoTexto(font, prefix);
		sp.width = std::max(0, nextX - prevX);
		prevX = nextX;
		rl.spans.push_back(std::move(sp));
		i = j;
	}
	outLines.push_back(std::move(rl));
}

void ConstruirLayout(
	RichCardTextCache& cache,
	irr::gui::CGUITTFont* font,
	const std::wstring& text,
	int wrapWidth,
	bool highlight) {
	cache.lines.clear();
	if(!font || wrapWidth <= 8)
		return;

	// Procesar parrafo por parrafo separado por '\n'
	int nextGroup = 1;
	size_t pStart = 0;
	const size_t totalN = text.size();
	while(pStart < totalN) {
		size_t pEnd = pStart;
		while(pEnd < totalN && text[pEnd] != L'\n')
			++pEnd;

		// Limpiar '\r' del parrafo
		std::wstring para;
		para.reserve(pEnd - pStart);
		for(size_t k = pStart; k < pEnd; ++k) {
			if(text[k] != L'\r')
				para.push_back(text[k]);
		}

		std::vector<CharTag> tags;
		if(highlight)
			EtiquetarParrafo(para, tags, nextGroup);
		else
			tags.assign(para.size(), CharTag{});

		// Envolver palabras conservando las etiquetas (kwId, matchGroup) por caracter
		std::wstring lineStr;
		std::vector<CharTag> lineTags;
		std::wstring wordStr;
		std::vector<CharTag> wordTags;

		auto flushWord = [&]() {
			if(wordStr.empty())
				return;
			if(lineStr.empty()) {
				lineStr = wordStr;
				lineTags = wordTags;
			} else {
				const std::wstring prueba = lineStr + L" " + wordStr;
				if(AnchoTexto(font, prueba) <= wrapWidth) {
					// El espacio hereda la etiqueta si ambos lados pertenecen a la misma frase clave
					CharTag spaceTag{};
					if(!lineTags.empty() && !wordTags.empty() &&
					   lineTags.back().kwId >= 0 &&
					   lineTags.back().matchGroup == wordTags.front().matchGroup) {
						spaceTag = lineTags.back();
					}
					lineStr.push_back(L' ');
					lineTags.push_back(spaceTag);
					lineStr.append(wordStr);
					lineTags.insert(lineTags.end(), wordTags.begin(), wordTags.end());
				} else {
					FinalizarLinea(font, lineStr, lineTags, cache.lines);
					lineStr = wordStr;
					lineTags = wordTags;
				}
			}
			wordStr.clear();
			wordTags.clear();
		};

		for(size_t i = 0; i < para.size(); ++i) {
			const wchar_t ch = para[i];
			if(ch == L' ' || ch == L'\t') {
				flushWord();
			} else {
				wordStr.push_back(ch);
				wordTags.push_back(tags[i]);
			}
		}
		flushWord();

		if(!lineStr.empty() || para.empty())
			FinalizarLinea(font, lineStr, lineTags, cache.lines);

		if(pEnd >= totalN)
			break;
		pStart = pEnd + 1;
	}
}

// Estado global del tooltip de palabra clave bajo el raton en el frame actual
struct HoverTooltipState {
	bool frameActive = false;
	int kwId = -1;
	irr::core::recti anchorRect;
	irr::core::recti panelRect;

	// Suavizado visual entre frames
	int lastKwId = -1;
	double appearTime = 0.0;
} gTip;

SColor BrillarColor(SColor c, float boost) {
	auto ch = [&](irr::u32 v) {
		return (irr::u32)std::min(255.f, (float)v + (255.f - (float)v) * boost);
	};
	return SColor(c.getAlpha(), ch(c.getRed()), ch(c.getGreen()), ch(c.getBlue()));
}

} // namespace

void BeginCardTextTooltipFrame() {
	gTip.frameActive = false;
	gTip.kwId = -1;
}

void PrepareRichCardText(
	RichCardTextCache& cache,
	irr::gui::CGUITTFont* font,
	uint32_t code,
	const std::wstring& text,
	int wrapWidth,
	float lineHeightScale,
	float& outTotalHeight,
	float& outLineHeight) {
	if(!font) {
		outLineHeight = 16.f;
		outTotalHeight = 0.f;
		return;
	}
	const int fontH = (int)font->getDimensionustring(irr::core::ustring(L"Ag")).Height;
	const int lh = std::max(10, (int)(fontH * lineHeightScale));
	outLineHeight = (float)lh;

	const bool wantHighlight = !gGameConfig || gGameConfig->ultra_card_keywords;
	const size_t hash = std::hash<std::wstring>{}(text);
	if(cache.code != code || cache.wrapWidth != wrapWidth || cache.fontHeight != fontH ||
	   cache.highlighted != wantHighlight || cache.textHash != hash) {
		cache.code = code;
		cache.wrapWidth = wrapWidth;
		cache.fontHeight = fontH;
		cache.highlighted = wantHighlight;
		cache.textHash = hash;
		ConstruirLayout(cache, font, text, wrapWidth, wantHighlight);
	}
	outTotalHeight = (float)(lh * cache.lines.size());
}

void DrawRichCardText(
	const RichCardTextCache& cache,
	irr::gui::CGUITTFont* font,
	const irr::core::recti& viewRect,
	const irr::core::recti& panelRect,
	float scrollY,
	float alpha,
	SColor baseColor,
	float lineHeight,
	bool allowHover) {
	if(!font || alpha <= 0.01f || cache.lines.empty())
		return;
	auto g = mainGame;
	const int lh = std::max(10, (int)lineHeight);
	const auto mpos = (g && g->device) ? g->device->getCursorControl()->getPosition() : irr::core::vector2di(-9999, -9999);
	const bool mouseInView = allowHover && cache.highlighted && viewRect.isPointInside(mpos);

	// Paso 1: detectar si el raton esta sobre alguna palabra clave visible
	int hoveredGroup = -1;
	int hoveredKw = -1;
	irr::core::recti hoveredRect;
	if(mouseInView) {
		int y = viewRect.UpperLeftCorner.Y - (int)scrollY;
		for(const auto& line : cache.lines) {
			if(y + lh >= viewRect.UpperLeftCorner.Y && y <= viewRect.LowerRightCorner.Y) {
				if(mpos.Y >= y && mpos.Y < y + lh) {
					for(const auto& sp : line.spans) {
						if(sp.kwId < 0 || sp.kwId >= NUM_GLOSARIO || sp.width <= 0)
							continue;
						const int sx0 = viewRect.UpperLeftCorner.X + sp.xOff;
						const int sx1 = sx0 + sp.width;
						if(mpos.X >= sx0 - 1 && mpos.X <= sx1 + 1) {
							hoveredGroup = sp.matchGroup;
							hoveredKw = sp.kwId;
							hoveredRect = irr::core::recti(sx0, y, sx1, y + lh);
							break;
						}
					}
					break;
				}
			}
			y += lh;
		}
	}

	if(hoveredKw >= 0 && hoveredKw < NUM_GLOSARIO) {
		gTip.frameActive = true;
		gTip.kwId = hoveredKw;
		gTip.anchorRect = hoveredRect;
		gTip.panelRect = panelRect;
	}

	// Paso 2: dibujar cada linea y sus spans (con realce suave solo en la palabra bajo el raton)
	const float s = (g && g->driver) ? ((float)g->driver->getScreenSize().Height / 640.f) : 1.f;
	auto conAlfa = [&](SColor c) {
		return SColor((irr::u32)(c.getAlpha() * alpha), c.getRed(), c.getGreen(), c.getBlue());
	};

	int y = viewRect.UpperLeftCorner.Y - (int)scrollY;
	for(const auto& line : cache.lines) {
		if(y + lh >= viewRect.UpperLeftCorner.Y && y <= viewRect.LowerRightCorner.Y) {
			for(const auto& sp : line.spans) {
				if(sp.text.empty())
					continue;
				const int sx0 = viewRect.UpperLeftCorner.X + sp.xOff;
				const bool isKw = (sp.kwId >= 0 && sp.kwId < NUM_GLOSARIO);
				const bool isHov = isKw && (sp.matchGroup == hoveredGroup);

				SColor col = baseColor;
				if(isKw) {
					col = ColorCategoria(GLOSARIO[sp.kwId].cat);
					if(isHov) {
						// Suave capsula luminosa de enfoque detras de la palabra (recortada al area visible)
						const float hx0 = std::max((float)viewRect.UpperLeftCorner.X, (float)sx0 - 2.5f * s);
						const float hy0 = std::max((float)viewRect.UpperLeftCorner.Y, (float)y + 0.5f * s);
						const float hx1 = std::min((float)viewRect.LowerRightCorner.X, (float)(sx0 + sp.width) + 2.5f * s);
						const float hy1 = std::min((float)viewRect.LowerRightCorner.Y, (float)(y + lh) - 0.5f * s);
						if(hx1 > hx0 + 2.f && hy1 > hy0 + 2.f) {
							const SColor bgTop((irr::u32)(58 * alpha), col.getRed(), col.getGreen(), col.getBlue());
							const SColor bgBot((irr::u32)(34 * alpha), col.getRed(), col.getGreen(), col.getBlue());
							const SColor bgBrd((irr::u32)(150 * alpha), col.getRed(), col.getGreen(), col.getBlue());
							if(!PillSDF(hx0, hy0, hx1, hy1, bgTop, bgBot, bgBrd, 4.f * s, std::max(0.8f, 0.9f * s), 0.25f, 1.f))
								RectV(hx0, hy0, hx1, hy1, bgTop, bgBot);
						}
						col = BrillarColor(col, 0.35f);
					}
				}

				const irr::core::recti rSpan(sx0, y, sx0 + sp.width + 8, y + lh);
				font->drawustring(irr::core::ustring(sp.text.c_str()), rSpan, conAlfa(col), false, true, &viewRect);
			}
		}
		y += lh;
	}
}

void DrawCardTextTooltip() {
	if(!gTip.frameActive || gTip.kwId < 0 || gTip.kwId >= NUM_GLOSARIO) {
		gTip.lastKwId = -1;
		return;
	}
	if(IsSettingsOpen() || IsFileSaveOpen()) {
		gTip.lastKwId = -1;
		return;
	}
	auto g = mainGame;
	if(!g || !g->driver)
		return;

	FuentesHUD();
	FuentesPanel();
	auto* fBody = fMini ? fMini : fTexto;
	auto* fTitle = fPan ? fPan : fBody;
	if(!fBody || !fTitle)
		return;

	const double now = TiempoSegundos();
	if(gTip.lastKwId != gTip.kwId) {
		if(gTip.lastKwId < 0)
			gTip.appearTime = now;
		gTip.lastKwId = gTip.kwId;
	}
	const float tFade = clamp01((float)((now - gTip.appearTime) / 0.11));
	const float a = easeOutCubic(tFade);

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;

	const KwDef& kw = GLOSARIO[gTip.kwId];
	const SColor acento = ColorCategoria(kw.cat);
	const std::wstring title = Tr(kw.titleEn, kw.titleEs);
	const std::wstring catLabel = EtiquetaCategoria(kw.cat);
	const std::wstring desc = Tr(kw.descEn, kw.descEs);

	const float padX = 12.f * s;
	const float padY = 9.f * s;
	const float accentBarW = 3.f * s;
	const float leftPad = padX + accentBarW + 5.f * s;
	const float tipW = std::min(W - 24.f * s, 268.f * s);
	const int bodyWrapW = std::max(100, (int)(tipW - leftPad - padX));

	const auto lines = Envolver(fBody, desc, bodyWrapW);
	const float headH = 22.f * s;
	const float divGap = 6.f * s;
	const float bodyLH = std::max(13.f * s, (float)fBody->getDimensionustring(irr::core::ustring(L"Ag")).Height * 1.18f);
	const float tipH = padY + headH + divGap + (float)lines.size() * bodyLH + padY;

	// Colocacion inteligente en 4 posiciones para no tapar el texto de la carta que el jugador esta leyendo
	const float margin = 10.f * s;
	const float gap = 12.f * s;
	float x0 = 0.f, y0 = 0.f;

	if((float)gTip.panelRect.LowerRightCorner.X + gap + tipW <= W - margin) {
		// 1. A la derecha del panel (Panel de duelo e Inspector de Mazos)
		x0 = (float)gTip.panelRect.LowerRightCorner.X + gap;
		y0 = (float)gTip.anchorRect.UpperLeftCorner.Y - 8.f * s;
	} else if((float)gTip.panelRect.LowerRightCorner.Y + gap + tipH <= H - margin) {
		// 2. Debajo del panel (Carta de reaccion wQuery, sin tapar botones Si/No)
		x0 = (float)gTip.anchorRect.getCenter().X - tipW * 0.5f;
		y0 = (float)gTip.panelRect.LowerRightCorner.Y + gap;
	} else if((float)gTip.panelRect.UpperLeftCorner.Y - gap - tipH >= margin) {
		// 3. Encima del panel
		x0 = (float)gTip.anchorRect.getCenter().X - tipW * 0.5f;
		y0 = (float)gTip.panelRect.UpperLeftCorner.Y - gap - tipH;
	} else {
		// 4. A la izquierda del panel (fallback)
		x0 = (float)gTip.panelRect.UpperLeftCorner.X - gap - tipW;
		y0 = (float)gTip.anchorRect.UpperLeftCorner.Y - 8.f * s;
	}

	x0 = std::max(margin, std::min(W - tipW - margin, x0));
	y0 = std::max(margin, std::min(H - tipH - margin, y0));
	const float slideY = (1.f - a) * 4.f * s;
	y0 += slideY;
	const float x1 = x0 + tipW;
	const float y1 = y0 + tipH;

	// Fondo Glassmorphism GPU
	const SColor brdBase(215, acento.getRed(), acento.getGreen(), acento.getBlue());
	const SColor brdCol((irr::u32)(215 * a), acento.getRed(), acento.getGreen(), acento.getBlue());
	if(!PanelVidrio(x0, y0, x1, y1, SColor(214, 15, 20, 34), SColor(238, 9, 12, 23), brdBase, 10.f, a, 0.92f)) {
		RectV(x0, y0, x1, y1, SColor((irr::u32)(242 * a), 16, 20, 34), SColor((irr::u32)(248 * a), 9, 12, 22));
		Contorno(x0, y0, x1 - 1, y1 - 1, 1, brdCol);
	}

	// Barra de acento semantica izquierda
	RectV(x0 + 5.f * s, y0 + 8.f * s, x0 + 5.f * s + accentBarW, y1 - 8.f * s,
		  SColor((irr::u32)(245 * a), acento.getRed(), acento.getGreen(), acento.getBlue()),
		  SColor((irr::u32)(135 * a), acento.getRed(), acento.getGreen(), acento.getBlue()));

	// Cabecera: chip de categoria a la derecha + titulo de palabra clave a la izquierda
	const float badgeW = std::min(tipW * 0.44f, (float)AnchoTexto(fBody, catLabel) + 14.f * s);
	const float bx1 = x1 - padX;
	const float bx0 = bx1 - badgeW;
	const float by0 = y0 + padY + 1.f * s;
	const float by1 = y0 + padY + headH - 2.f * s;
	const SColor bTop((irr::u32)(68 * a), acento.getRed(), acento.getGreen(), acento.getBlue());
	const SColor bBot((irr::u32)(36 * a), acento.getRed(), acento.getGreen(), acento.getBlue());
	const SColor bBrd((irr::u32)(155 * a), acento.getRed(), acento.getGreen(), acento.getBlue());
	if(!PillSDF(bx0, by0, bx1, by1, bTop, bBot, bBrd, 6.f * s, std::max(0.8f, 0.9f * s), 0.30f, 1.f))
		RectV(bx0, by0, bx1, by1, bTop, bBot);
	Texto(fBody, catLabel, irr::core::recti((int)bx0, (int)by0, (int)bx1, (int)by1),
		  SColor((irr::u32)(245 * a), BrillarColor(acento, 0.35f).getRed(), BrillarColor(acento, 0.35f).getGreen(), BrillarColor(acento, 0.35f).getBlue()),
		  true);

	const irr::core::recti rTitle((int)(x0 + leftPad), (int)(y0 + padY), (int)(bx0 - 6.f * s), (int)(y0 + padY + headH));
	auto* fUseTitle = AnchoTexto(fTitle, title) > rTitle.getWidth() ? fBody : fTitle;
	const SColor tCol = BrillarColor(acento, 0.45f);
	Texto(fUseTitle, title, rTitle, SColor((irr::u32)(255 * a), tCol.getRed(), tCol.getGreen(), tCol.getBlue()), false, &rTitle);

	// Linea divisoria sutil
	const float divY = y0 + padY + headH + 2.f * s;
	RectH(x0 + leftPad, divY, x1 - padX, divY + 1.f,
		  SColor((irr::u32)(105 * a), acento.getRed(), acento.getGreen(), acento.getBlue()),
		  SColor((irr::u32)(14 * a), acento.getRed(), acento.getGreen(), acento.getBlue()));

	// Cuerpo explicativo
	float ly = y0 + padY + headH + divGap;
	const SColor bodyCol((irr::u32)(240 * a), 228, 234, 246);
	for(const auto& l : lines) {
		Texto(fBody, l, irr::core::recti((int)(x0 + leftPad), (int)ly, (int)(x1 - padX), (int)(ly + bodyLH)), bodyCol, false);
		ly += bodyLH;
	}
}

} // namespace fino
} // namespace ygo

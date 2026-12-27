#ifndef FINO_FX_H
#define FINO_FX_H

// EDOPro Fino: efectos visuales extra (solo cliente, no toca reglas ni red).
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace irr { struct SEvent; namespace core { template<class T> class rect; typedef rect<int32_t> recti; } namespace video { struct S3DVertex; class ITexture; } }
namespace ygo {
class ClientCard;
namespace fino {

enum class Summon { NORMAL, SPECIAL, FLIP };

// Llamar desde el hilo del duelo (con gMutex tomado). Devuelve cuantos frames (a 60 fps) hay que esperar,
// o 0 si no hay animacion Fino (y hay que usar la animacion original).
int StartSummon(ClientCard* pcard, uint32_t code, Summon tipo);
// true mientras la carta no debe dibujarse en el campo (todavia esta "en el aire").
bool HidesCard(const ClientCard* pcard);
// carta de la mano bajo el raton: se inclina en 3D hacia donde esta el raton (m16 = matriz de mundo 4x4)
bool InclinarMano(const ClientCard* pcard, float* m16);
// dibuja una carta del tablero o mano (cara o reverso) usando el shader GPU unificado.
// devuelve true si se renderizo por shader; false para usar el material fijo clasico.
bool DrawFieldCard(const ClientCard* pcard, irr::video::ITexture* tex, bool isFront, const float* worldMat16);
void MoverCarta(ClientCard* pcard, uint32_t movetime);
void DeformarCarta(const ClientCard* pcard, float* m16);
void ReiniciarPrincipios();
void ChoqueManos(uint32_t codigo, float cuadro);
extern uint32_t codigo_posicion; // carta del selector de posicion
// true mientras corre una animacion Fino (para apagar la presentacion vieja).
bool Active();
// Antes de dibujar el campo 3D (sacudida de camara).
void Before3D();
// Al final del frame, encima de todo (2D).
void Draw2D();
// Herramienta de pruebas: abre una repeticion y guarda capturas si hay variables de entorno FINO_*.
void DevTick();
// HUD: vidas (true = ya se dibujaron, saltar las originales)
bool DrawLP();
// contador de pilas (mazo, cementerio...). true = ya se dibujo
bool Badge(const wchar_t* texto, size_t largo, int x, int y);
// aura de cartas poderosas y luz del mazo (antes de dibujar las cartas)
void DrawAuras();
// reloj del HUD (despues de la interfaz)
void DrawHUD();
// rueda del raton sobre el panel (true = se uso)
bool Rueda(float delta, int x, int y);
bool SobrePanelCarta(int x, int y);
bool InvocacionGrande(uint32_t code, bool normal);
void EsperarInvocacion(ClientCard* pcard);
void Levantar(ClientCard* pcard, int frames, float alto);
// viaje animado (cementerio, mano, mazo, destierro): mueve la carta y devuelve frames (0 = normal)
int Viajar(ClientCard* pcard, uint32_t desde, uint32_t hasta, uint32_t razon, uint32_t pos_antes = 0, bool control = false);
// robo: mueve la carta robada y devuelve frames a esperar (0 = normal)
int Robar(ClientCard* pcard, bool primera);
// cambio de posicion (volteo / ataque-defensa): mueve la carta y devuelve frames (0 = normal)
int Voltear(ClientCard* pcard, uint32_t antes, uint32_t ahora);
// activacion (eslabon = numero de cadena): frames a esperar (0 = animacion original)
int Activar(ClientCard* pcard, uint32_t code, int eslabon);
// resolucion del eslabon: frames a esperar (0 = animacion original)
int Resolver(int eslabon, int total);
// barra de botones redondos: true si el evento del raton fue para ella
bool Barra(const irr::SEvent& ev);
// dibujo de las animaciones (campo y 2D) y estado de la pestana abierta
void DibujarAnimCampo();
void DibujarAnim2D();
bool PestanaAbierta(bool duelo);
// segunda tanda (duel/fino_anim2.inc): devuelven frames a esperar (0 = animacion original)
int Negar(ClientCard* pcard);
int Objetivo(ClientCard* pcard);
int Barajar(int jugador);
int Revelar(uint32_t code);
int Lanzar(bool dado, const std::vector<int>& res);
void Fase(uint16_t fase);
void RomperCarta(ClientCard* pcard, bool boca_arriba);
bool DibujarAtributo(uint32_t tipo, uint32_t attr, float cx, float cy, float tam, float a);
bool DibujarCara(int jugador, float cx, float cy, float tam);
void DibujarExtrasCampo(float dt);
void DibujarExtras2D(float dt);
void ReiniciarExtras();
bool ClicFases(const irr::SEvent& ev);
// sonidos propios: true si sono (si no, que suene el de EDOPro)
bool Sonido(const char* nombre);
// partes del tablero (piedras de fase): se pintan despues del tablero y antes de las cartas
void DibujarTablero();
// resplandor (azul: se puede escoger; amarillo: raton encima) en vez de las lineas blancas
void MarcarZona(const irr::video::S3DVertex* v, int tipo);
void MarcarCarta(const irr::video::S3DVertex* v, int tipo);
bool PeligroResaltado(const ClientCard* c);
bool SonidoDano();
// efectos escogidos en el Reproductor (duel/fino_efectos.inc)
void AreaActivar(ClientCard* pcard, uint32_t code);
void Destellos(ClientCard* pcard);
bool DibujarFondoDuelo();
void Esperando(bool si);
bool InvocacionExplota(uint32_t code);
void CambiarFondo();
irr::video::ITexture* TexActivable(irr::video::ITexture* original);
// sonidos escogidos en el Reproductor (varios por momento, uno al azar)
bool SonidoMomento(const char* clave);
bool SonidoUltra(const char* clave, float cooldownMs = 0.f);
bool SonidoGolpe(int dano);
bool SonidoActivar(uint32_t code);
bool SonidoInvocar(uint32_t code, const char* tipo, bool normal);
// panel lateral estilo Master Duel (antes de la interfaz)
void DrawPanel();
// arco de caida al entrar al campo: devuelve frames del movimiento (0 = movimiento normal)
int ArcoMovimiento(ClientCard* pcard, uint32_t desde, uint32_t hasta, uint32_t posicion);
// ataque animado: devuelve frames a esperar (0 = flecha original)
int StartAttack(ClientCard* atacante, ClientCard* objetivo, float xd, float yd);
// desplazamiento de la carta que esta atacando (legacy compat) y transformacion 3D completa (atacante + defensor + estela 3D)
bool AtaqueOffset(const ClientCard* pcard, float* x, float* y, float* z);
bool AtaqueTransform(const ClientCard* pcard, float* m16);
bool AtaqueFantasmaTransform(const ClientCard* pcard, int paso, float* m16, float* outAlpha);
// altura extra de la carta durante el arco (0 si no tiene)
float ArcoAltura(const ClientCard* pcard, float restante_ms);
// Editor de Mazos moderno (ui/fino_deck.cpp)
void DeckInit();
void DeckEnd();
void DeckResetScroll();
bool DeckEscape();
bool DeckHitTest(int rx, int ry, int& out_pos, int& out_seq, uint32_t& out_code, int& out_is_lastcard);
void DrawModernDeckBuilder();
void DrawDeckOverlay();
bool DeckEvent(const irr::SEvent& ev);
// Buscador de Servidores moderno (ui/fino_servers.cpp)
void DrawServerBrowser();
void DrawServerOverlay();
bool ServerEvent(const irr::SEvent& ev);
// Lobby / Sala de espera y modal de contrasena (ui/fino_lobby.cpp)
bool IsLobbyActive();
bool IsRoomPasswordOpen();
void DrawLobby();
void DrawLobbyOverlay();
bool LobbyEvent(const irr::SEvent& ev);
// Menu Principal moderno (ui/fino_home.cpp)
bool IsMainMenuActive();
bool DrawModernMenuBackground();
void DrawMainMenu();
bool MainMenuEvent(const irr::SEvent& ev);
// Menu Global de Ajustes Glassmorphism (ui/fino_settings.cpp)
void PrepareSettingsWindow();
void DrawSettingsModal();
bool SettingsEvent(const irr::SEvent& ev);
bool IsSettingsOpen();
// Modal Glassmorphism de Guardar Repeticion / Archivo (ui/fino_menus.cpp)
void PrepareFileSaveModal();
void DrawFileSaveModal();
bool FileSaveEvent(const irr::SEvent& ev);
bool IsFileSaveOpen();
// Registro de duelo estilo Master Duel (ui/fino_duel_panels.cpp)
enum class LogTipo : uint8_t {
	TURNO,
	FASE,
	INVOCAR,
	COLOCAR,
	ACTIVAR,
	NEGAR,
	ATAQUE,
	VIDA,
	MOVER,
	ROBO,
	INFO
};
void LogLimpiar();
void LogTurno(int turno, int jugador);
void LogFase(uint16_t fase);
void LogCarta(LogTipo tipo, int jugador, uint32_t code, uint32_t p1 = 0, uint32_t p2 = 0, uint32_t p3 = 0);
void LogVida(int jugador, int delta, int nuevoLP, int modo);
void LogRobo(int jugador, int cantidad);
void LogNativo(const wchar_t* texto, int param = 0);

}
}

#endif

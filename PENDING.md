# Pendientes — EDOPro Ultra (macOS / Fino)

Registro vivo de bugs, tareas y mejoras pendientes del proyecto. Al completar cada ítem, marcarlo como `[x]` o moverlo a **Completado**.

## Bugs críticos (Bloqueantes)
*(Sin bloqueantes activos)*

## Rediseño de UI — Editor de Mazos (Deck Builder)
- [ ] **Refinamientos post-prueba del Deck Builder:** Ajustar detalles visuales o agregar toggle de vista en cuadrícula si hace falta tras probar la primera versión en vivo.

## Compatibilidad y calidad visual en macOS
- [ ] **Imágenes HD offline de cartas (opcional):** Decidir si descargar/extraer el paquete offline completo (~2.5 GB) o mantener la descarga automática desde YGOPRODeck (`pics/`).
- [ ] **Soporte para IA offline (WindBot) en macOS:** Verificar si Mono está instalado y si WindBot funciona correctamente desde el cliente compilado.

## Infraestructura y desarrollo
- [ ] **Script de compilación rápida para macOS:** Crear un script reproducible (ej. `build_mac.sh`) para compilar `ygoprodll`, actualizar `EDOPro-Fino/EDOPro.app` y firmarlo en un solo comando.
- [ ] **Limpiar `.DS_Store` en `.gitignore`:** Agregar `.DS_Store` al `.gitignore` raíz del repositorio.

## Completado
- [x] **QoL en Duelo: Atajos de teclado para reaccionar a efectos y scroll lineal en descripciones (`fino_menus.inc`, `fino_anim.inc`, `fino_fx.cpp`, `fino_deck.inc`, `CIrrDeviceOSX.mm`, `premake5.lua`):**
  - Atajos de teclado en diálogos de reacción (`wQuery`): `Space` / `Enter` para **Aceptar (Sí)** y `Delete` / `Backspace` / `Esc` para **Rechazar (No)** (con indicadores visuales `[Space]` y `[Del / Esc]` y protección anti-doble-disparo); además `Del`/`Esc` cancela cadenas activas (`btnCancelOrFinish`), `Space`/`Enter`/`Esc` cierra avisos (`wMessage`), y se desactivó el minimizado con `Esc` en [event_handler.cpp](file:///Users/georgeschakour/Coding/EDOPro-Ultra/codigo/gframe/event_handler.cpp) y [menu_handler.cpp](file:///Users/georgeschakour/Coding/EDOPro-Ultra/codigo/gframe/menu_handler.cpp) (que además se disparaba al soltar la tecla).
  - Scroll lineal en descripciones largas: corregido el bug de `CIrrDeviceOSX.mm` que multiplicaba la rueda/trackpad por `10x` en macOS (ahora usa `scrollingDeltaY / 24` para trackpad y `deltaY` para ratón), paso lineal proporcional a altura de línea (`~2.2` líneas/tick) y barra de scroll arrastrable con ratón en el panel izquierdo de duelo, en la carta de respuesta en cadena y en el inspector del Deck Builder.
  - Compatibilidad Windows/MSVC reforzada: añadido `/utf-8` en `codigo/premake5.lua` (para compilar sin mojibake todos los símbolos Unicode/español) y `#include <functional>` explícito en `fino_fx.cpp`.
- [x] **Fix definitivo del cursor I-Beam en macOS (`CIrrDeviceOSX.mm` en `libIrrlicht.a`, `menu_handler.cpp`, `event_handler.cpp`):** Anulado `resetCursorRects`/`cursorUpdate:` en `CIrrDelegateOSX` (subclase de `NSTextView` que forzaba el cursor I-Beam en toda la vista), añadido `[currentCursor set]` inmediato en `changeCursorIcon()`, y eliminado el manejador duplicado de `EGET_ELEMENT_HOVERED` en `menu_handler.cpp`.
- [x] **Mejoras v2 del Buscador de Servidores, Crear Sala moderno y Scrollbars arrastrables (`fino_servers.inc`, `fino_deck.inc`, `duelclient.cpp`, `menu_handler.cpp`):**
  - Clipping limpio del scroll de la lista de salas (las tarjetas ya no se montan sobre la barra de filtros ni la barra inferior).
  - Tooltips bilingües (EN/ES) explicativos en cada filtro y botón superior.
  - Botón `Refresh` / `Actualizar` centrado y compactado.
  - Modal moderno 100% personalizado de **Crear Sala** (`SP_CREATE_ROOM`) con presets de modo (`1v1 Single`, `1v1 Match Bo3`, `2v2 Tag`, `2v2 Relay`), Banlist, pool de cartas, Master Rule, LP, Tiempo, opciones y campos de Notas/Contraseña (más acceso rápido a `Opciones clásicas...`).
  - Scrollbars clicables y arrastrables con el ratón tanto en el Buscador de Servidores (lista y dropdowns) como en el Deck Builder (catálogo, inspector de texto y dropdowns).
  - Nombres de jugadores en las filas destacados con color accent dorado y separador `vs` suave.
  - Carga automática de las salas del servidor seleccionado nada más entrar a la pantalla de Servidores.
- [x] **Rediseño moderno del Buscador de Servidores (`fino_servers.inc`, `server_lobby.cpp`, `menu_handler.cpp`, `game.cpp`):** UI 100% personalizada bilingüe (EN/ES) con barra superior (`← Back`/`Esc`, selector flotante de servidor, Nickname, `Refresh`, `+ Create Room`), filtros en vivo (`Open` / `In Duel` / `Locked`, pool `All` / `OCG` / `TCG` / `TCG/OCG`, Banlist flotante y buscador instantáneo), filas modernas con badges de formato/banlist y botones directos `Join` / `Spectate` + doble clic.
- [x] **Tooltips explicativos y pastilla de Banlist/Formato en el Deck Builder (`fino_deck.inc`):** Al pasar el cursor sobre cualquier carta con icono de restricción (Prohibida, Limitada, Semi-Limitada, Leyenda, fuera de whitelist o choque de formato OCG/TCG/Anime/Pre-release) aparece un tooltip flotante y una pastilla en el Inspector Izquierdo explicando el motivo, el límite de copias de la banlist activa y si excedes el máximo permitido en tu mazo (en EN/ES).
- [x] **Soporte nativo Retina 2x (HiDPI) en macOS (`CIrrDeviceOSX.o` en `libIrrlicht.a`, `osx_menu.mm`, `utils_gui.cpp`, `game.cpp`):** Activado `setWantsBestResolutionOpenGLSurface:YES`, conversión automática de ventana/resize/ratón/IME con `convertRectToBacking:`/`backingScaleFactor`, auto-detección de `dpi_scale` en macOS y fuente base nítida (`Arial.ttf` + fallback `NotoSansJP-Regular.otf`).
- [x] **Fixes + Multiidioma (EN/ES) + Diálogo moderno de Filtros Avanzados en Deck Builder (`fino_deck.inc`, `deck_con.cpp`):** Corregido el despacho de botones ocultos vía `DeckBuilder::TriggerButton()` (Sort, Shuffle, Hand Test, Save/Save As/Rename/Clear/Delete, YDKE, Siding); soporte bilingüe automático (Español e Inglés con fallback a Inglés); diálogo 100% personalizado de Filtros Avanzados con chips de Categoría, Subtipo, Atributo, Nivel 1–12, Banlist/Formato, ATK/DEF/Escala con auto-filtro, Efectos, Flechas Link y toggle Anime/No oficiales.
- [x] **Editor de Mazos 100% personalizado estilo Master Duel (`fino_deck.inc`, `drawing.cpp`, `deck_con.cpp`, `game.cpp`):** Ocultadas todas las cajas grises legacy de Irrlicht; barra superior minimalista con `← Volver`, dropdowns flotantes de Mazo/Banlist/Más, inspector izquierdo 3D foil con scroll suave y `+ Al Mazo`/`+ Al Side`, lienzo central espacioso con barra Monstruo/Magia/Trampa, y galería visual de 4 columnas con badges `×N` y filtros rápidos.
- [x] **Suavizado de fuentes FreeType en macOS (`CGUITTFont.cpp`, `CGUITTFont.h`, `fino_fx.cpp`, `system.conf`):** Intérprete FreeType `v40` + `FT_LOAD_TARGET_LIGHT`, sombras limpias en `Texto()`, fuente base San Francisco (`SFNS.ttf` 14) + `antialias = 4`.
- [x] **Crash al espectear / iniciar duelo en macOS:** Corregida la carga de texturas OpenGL fuera del hilo principal en `ygo::fino::AreaActivar()` (`fino_efectos.inc`), difiriéndola a `DibujarAreas()` con `std::mutex`.
- [x] **Fuentes multiplataforma en HUD y letreros (`fino_fx.cpp`, `fino_anim.inc`):** Reemplazadas las rutas hardcodeadas de Windows por `BuscarFuenteSistema(EstiloFuente)` con soporte para Windows, macOS, Linux y fallback a `gGameConfig->textfont`.
- [x] Compilación nativa de `ygoprodll` para macOS Apple Silicon (`arm64`) usando caché precompilado de `vcpkg` y `miniaudio`.
- [x] Shims de compatibilidad POSIX/macOS iniciales en `codigo/gframe/fino_fx.cpp`, `codigo/gframe/fino_carta3d.inc` y `codigo/premake5.lua`.
- [x] Configuración de carpeta lista para jugar (`EDOPro-Fino/`) con base macOS 41.0.2 + música, sonidos, texturas e idiomas de EDOPro Fino 1.2 + symlink en `/Applications/EDOPro Fino.app`.
- [x] Exclusión de `codigo/vcpkg2/` y `/EDOPro-Fino/` en `.gitignore`.

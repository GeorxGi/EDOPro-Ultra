# AGENTS.md — EDOPro Ultra

Guía operativa y registro arquitectónico del proyecto **EDOPro Ultra** para mantener continuidad entre sesiones.

## Objetivo del proyecto
Construir un simulador de duelos de Yu-Gi-Oh! (basado en Project Ignis: EDOPro + capa visual Fino/Ultra) lo más visual, fluido y agradable posible estilo Master Duel, dirigido a **macOS Apple Silicon** y **Windows modernos** (sin prioridad por hardware antiguo).

---

## Tech Stack y Pipeline Gráfico
* **Lenguaje / Build:** C++17 (+ Objective-C++ en macOS), generado con **Premake5** (`codigo/premake5.lua`, `codigo/gframe/premake5.lua`) y dependencias estáticas vía **vcpkg** (`codigo/vcpkg2/`).
* **Motor de reglas:** `ocgcore` + scripts Lua cargados dinámicamente (`libocgcore.dylib` / `ocgcore.dll` vía `dllinterface.h`). Desacoplado de gráficos y UI.
* **Motor base / Ventana / Audio / Red:**
  * **Irrlicht 1.9** (fork custom de EDOPro, `libIrrlicht.a` estático) — ventana, eventos, driver gráfico y UI legacy (`irr::gui`).
  * **Audio:** `miniaudio` (principal en macOS/Windows).
  * **Red y datos:** `libevent`, `libcurl` + OpenSSL, `libgit2`/`libssh2`, `sqlite3`, `FreeType` (`CGUITTFont`), `fmt`, `discord-rpc`, `WindBot` (.NET / Mono).
* **API Gráfica y Shaders GPU (`codigo/gframe/fino/shaders/fino_shaders.h`, `fino_shaders_glsl.h`, `fino_shaders.cpp`):**
  * Corre sobre **OpenGL 2.1 (`GLSL 1.20`)** en macOS y Windows (`--no-direct3d`), porque `COpenGLDriver` de Irrlicht 1.9 usa llamadas legacy incompatibles con OpenGL 3.2+ Core en macOS.
  * Todas las fuentes GLSL viven aisladas en `fino/shaders/fino_shaders_glsl.h` y el pipeline C++/FBO en `fino/shaders/fino_shaders.cpp`, con **override opcional desde `./shaders/<nombre>`** y variantes preparadas para **`EDT_OGLES2` (`GLSL ES 1.00`)** pensando en una futura transición a **ANGLE → Metal/D3D11** o a un backend moderno (`SDL3 / SDL_GPU`).
  * El post-procesado preserva el **MSAA 4x nativo** del backbuffer capturando la escena con `glCopyTexSubImage2D` hacia una textura Irrlicht (restaurando estado GL para no romper `COpenGLCacheHandler`) y ejecutando Blur Gaussiano / Bloom en FBOs de `1/4` de resolución. En el Menú Principal, `DrawMenuBackground` genera el backdrop difuminado directo en FBO `1/4` res sin copiar el backbuffer MSAA.
  * **Regla GLSL macOS:** escribir siempre literales `float` explícitos (`0.0`, `1.0`, `vec2(0.0, 0.0)`), colocar `#version 120` en el primer byte del shader y evitar `pow(x, 2.0)` sobre valores potencialmente negativos (usar `x * x`).

---

## Compilación y Prueba Local (macOS Apple Silicon)

### Script rápido reproducible (recomendado)
```bash
# Compilación incremental rápida + instalación en EDOPro.app + firma ad-hoc
./scripts/build_mac.sh

# Regenerar Makefiles con premake5 (cuando se añaden, mueven o quitan archivos .cpp)
./scripts/build_mac.sh --regen

# Limpieza completa antes de compilar
./scripts/build_mac.sh --clean

# Compilar y empaquetar release .zip limpio en ./releases/ listo para distribuir
./scripts/release_mac.sh [--version vX.Y] [--skip-build] [--no-repos]
```
* `/Applications/EDOPro Fino.app` es un symlink a `EDOPro-Fino/EDOPro.app`: basta relanzar **EDOPro Fino** desde Spotlight tras ejecutar `./scripts/build_mac.sh`.
* **Windows:** requiere Visual Studio 2022 (`premake5.exe vs2022 --no-core=true --no-direct3d --sound=miniaudio,sfml --no-joystick=true` + `/utf-8`). Mantener código portable (en `fino/shaders/fino_shaders.cpp`, las funciones GL > 1.1 se resuelven con `wglGetProcAddress` en Windows).

---

## Mapa de Archivos Clave (`codigo/gframe/`)
Toda nuestra capa visual propia vive modularizada bajo `codigo/gframe/fino/` (dejando intactos los archivos upstream de EDOPro en `codigo/gframe/` para mantener compatibilidad):

* **Núcleo Fino (`codigo/gframe/fino/`):**
  * `fino/fino_fx.h`: API pública invocada desde EDOPro (`game.cpp`, `drawing.cpp`, `menu_handler.cpp`, `deck_con.cpp`, `event_handler.cpp`, `duelclient.cpp`, `client_card.cpp`).
  * `fino/fino_internal.h`: Cabecera interna compartida entre las unidades `.cpp` de Fino (primitivas 2D/Glassmorphism, fuentes, texturas, `Tr(en, es)`, `TiempoSegundos()` basado en `steady_clock` para animaciones a 60 FPS sin cuantización `float(u32)`, shims POSIX).
  * `fino/fino_fx.cpp`: HUD de duelo, LP, panel lateral izquierdo, invocaciones/ataques y primitivas compartidas (sin archivos `.inc`).
* **Shaders GPU (`codigo/gframe/fino/shaders/`):**
  * `fino/shaders/fino_shaders.h`: API pública de shaders y post-procesado.
  * `fino/shaders/fino_shaders_glsl.h`: Fuentes GLSL 1.20 / GLES2 1.00 aisladas (`card_holo`, `bloom_extract`, `gaussian_blur`, `bloom_composite`, `glass_panel`, `menu_bg`, `card_dissolve`, `shockwave`, `duel_bg`, `summon_vfx`).
  * `fino/shaders/fino_shaders.cpp`: Compilador GLSL, callbacks de uniforms, FBOs `1/4` res, `ProcessScenePostFX`, `DrawGlassPanel`, `DrawMenuBackground`, `DrawCardDissolve`, `TriggerShockwave` y `DrawDuelBackground`.
* **Módulos UI independientes (`codigo/gframe/fino/ui/` — compilación incremental rápida):**
  * `fino/ui/fino_home.cpp`: Menú Principal 100% personalizado estilo Master Duel (Glassmorphism 2 columnas, logo Kuriboh Alado `logo_ultra.png`, íconos HD `55..61`, barra superior con Ajustes/Info y modal de Versión/Repositorios, bilingüe `EN/ES`).
  * `fino/ui/fino_deck.cpp`: Editor de Mazos 100% personalizado (Glassmorphism, bilingüe EN/ES, filtros avanzados y tooltips de banlist).
  * `fino/ui/fino_servers.cpp`: Buscador de Servidores moderno y modal de Crear Sala (Glassmorphism, bilingüe EN/ES).
  * `fino/ui/fino_lobby.cpp`: Lobby / Sala de espera pre-duelo (`wHostPrepare`) y modal de contraseña de sala (`wRoomPassword`), bilingüe `EN/ES`, con selector de mazo filtrable y chat de sala integrado.
  * `fino/ui/fino_menus.cpp`: Menú flotante Glassmorphism de acciones de carta (colores semánticos, íconos HD `42..52`, tooltips contextuales de aprendizaje `EN/ES`), diálogos `wQuery`, `wOptions`, `wFileSave` y atajos (`Space`/`Enter`/`Del`/`Esc`).
  * `fino/ui/fino_chat.cpp`: Chat flotante de duelo estilo League of Legends (movible/redimensionable, auto-fade y hotkey `Enter`).
  * `fino/ui/fino_duel_log.cpp`: Duel Log estilo Master Duel con miniaturas interactivas, filtros y respeto de cartas ocultas.
  * `fino/ui/fino_quick_settings.cpp`: Drawer compacto de Ajustes Rápidos en Duelo sincronizado con `tabSettings`.
  * `fino/ui/fino_settings.cpp`: Menú Global de Ajustes Glassmorphism de 6 categorías (Visuales Ultra, Cliente, Duelo, Audio, Gráficos y Sistema), bilingüe `EN/ES`, con interruptores animados, sliders en vivo, desplegables flotantes, steppers/inputs numéricos y persistencia en `system.conf`.
  * `fino/ui/fino_card_text.cpp`: Motor bilingüe (`EN/ES`) de resaltado de palabras clave en descripciones de cartas con colores semánticos, caché de layout por píxel y tooltip explicativo Glassmorphism al pasar el ratón (usado en Panel de Duelo, Carta de Reacción `wQuery` e Inspector del Deck Builder).
  * `fino/ui/fino_selector.cpp`: Listas deslizables 3D / selector de posición / `CartaPanel3D`.
* **Efectos y Animaciones de Duelo (`codigo/gframe/fino/duel/` — unidades `.cpp` independientes):**
  * `fino/duel/fino_carta3d.cpp`: `DibujarCarta3D()` en GPU (1 quad, 1 pasada) + fallback fijo sin GLSL + carga de `textures/fino/foil_*.png`.
  * `fino/duel/fino_inspeccion.cpp`: Inspección grande con doble clic, `InclinarMano()`, `CartaEspecial()`, `DrawFieldCard()`.
  * `fino/duel/fino_anim.cpp`: Animaciones de duelo, cadenas y **dock vertical derecho Glassmorphism** (`ArmarBarra`, `DibujarBarra`, `DibujarPanelMusica`, `Barra`).
  * `fino/duel/fino_anim2.cpp`, `fino_efectos.cpp`, `fino_peligros.cpp`, `fino_principios.cpp`, `fino_mensajes.cpp`: Roturas/quemado, fases 3D con tooltips, áreas/fondos, insignias de peligro, sombras/foco, cinta de instrucciones y piedra-papel-tijera.
* **Puntos de enganche en EDOPro upstream (`codigo/gframe/`):**
  * `drawing.cpp` (`fino::DrawFieldCard`), `client_field.h/.cpp` y `event_handler.cpp` (hitbox de mano elevada), `game.cpp` (`MainLoop` + Post-FX), `menu_handler.cpp`, `deck_con.cpp`, `duelclient.cpp`, `client_card.cpp`.

---

## Convenciones de UI y Código
1. **Sistema Bilingüe (`EN / ES`):** usar siempre `Tr(L"English", L"Español")` (definido en `fino_fx.cpp`). Activa español si `gGameConfig->locale` empieza con `es`/`Es`, con **Inglés como fallback** para cualquier otro idioma. Nunca dejar textos de UI nuevos hardcodeados en un solo idioma.
2. **Lenguaje Visual (EDOPro Ultra):**
   * Base *midnight-obsidian* con acentos semánticos (oro para principal/activo, cian para auto/info, verde para confirmación/abierto, carmesí para peligro/rendirse).
   * Usar `PanelVidrio(...)` para paneles y modales (blur Gaussiano real en GPU + esquinas redondeadas SDF) y `PillSDF(...)` para botones/chips redondeados internos, manteniendo siempre fallback limpio si GLSL no está disponible.
   * Iconos vectoriales limpios desde `textures/fino/iconos.png` (`IconoAtlas`), evitando botones skeuomórficos antiguos o cajas grises de Irrlicht.
3. **Reglas de ingeniería:**
   * **Nunca ejecutar comandos Git de escritura** (`git add`, `git commit`, `git push`, etc.); solo inspección de lectura.
   * **Sin mocks ni stubs silenciosos** en código de producción.
   * **Entregas incrementales por etapas**, verificadas con build + pruebas reales antes de pasar a la siguiente etapa.
   * Consultar decisiones de diseño/arquitectura al usuario mediante opciones concretas antes de implementar.

---

## Registro de Etapas de Modernización
* [x] **Etapa 1 — Shaders GLSL + Carta 3D/Foil en GPU:** `fino_shaders.*`, port de `fino_carta3d.inc` (1 quad GPU, esquinas SDF, micro-paralaje, Fresnel/bisel) y extensión a mano/tablero (`DrawFieldCard` en `drawing.cpp`).
* [x] **Fix UX — Hitbox de cartas elevadas en mano:** proyección de 4 vértices + unión reposo/elevada y bounding box completo del abanico (`client_field.cpp`, `event_handler.cpp`).
* [x] **Etapa 2 — Post-Procesado GPU (Bloom + Glassmorphism):** captura MSAA-safe en GPU, FBOs `1/4` res con Blur Gaussiano separable 9-tap, Bloom aditivo en duelo y Glassmorphism real en Menú, Deck Builder, Servidores y Duelo.
* [x] **Etapa 2.5 — Rediseño bilingüe del Dock derecho de combate + `AGENTS.md`:** dock vertical Glassmorphism con iconos vectoriales, estados activos por color, tooltips redondeados, reproductor de música Glassmorphism y soporte `EN/ES`.
* [x] **Etapa 3 — Menú de acciones de carta Glassmorphism + íconos HD + tooltips contextuales para novatos (`EN/ES`):** íconos `42..52` redibujados en HD (`1024×1024`, 128 px/celda en `textures/fino/iconos.png`), barra flotante Glassmorphism con colores semánticos por acción, botones Sí/No renovados y tooltips contextuales adaptados a la carta tocada (sacrificios Lv 5–6/7+, Péndulo, Trampa turno siguiente, Volteo gratis, Defensa/Ataque).
* [x] **Etapa 4 — Menú Principal moderno Glassmorphism + fondo animado GPU (`menu_bg`) + íconos HD (`55..61`):** fondo animado 100% en GPU (`menu_bg` con aurora dorada/zafiro, hexgrid sutil, motas con paralaje y dither), layout asimétrico 2 columnas con logo `logo_ultra.png` (Kuriboh Alado), Hero dorado `Jugar Online`, cuadrícula 2×2 (Mazos, LAN+IA, Repeticiones, Puzzles), barra superior limpia sin `mTopMenu`/`wBtnSettings` legacy y modal Glassmorphism de Info/Versión (`fino/ui/fino_home.cpp`).
* [x] **Etapa 4.5 — Reorganización modular `codigo/gframe/fino/` + `scripts/build_mac.sh` + fixes del Menú Principal:**
  * Jerarquía modular `fino/{shaders,ui,duel}` + `fino_internal.h` + `fino_shaders_glsl.h` + 4 módulos UI en `.cpp` independientes (`fino_home.cpp`, `fino_deck.cpp`, `fino_servers.cpp`, `fino_menus.cpp`) para compilaciones incrementales rápidas y eliminación de `DibujarMenuInicio()` muerto.
  * Fix del botón **Settings** en el Menú Principal (abre `gSettings.window` directamente sin ser bloqueado por `IsTrulyVisible(wBtnSettings)`).
  * Fix de fluidez **60 FPS** en la animación del Menú Principal, logo Kuriboh y foil 3D: reemplazado `(float)getRealTime() / 1000.f` (cuantización IEEE-754 de ~256 ms ≈ 3.9 FPS en timestamps `u32` grandes) por `TiempoSegundos()` monotónico (`std::chrono::steady_clock`), eliminada la copia MSAA `glCopyTexSubImage2D` en el menú generando el blur directo en FBO `1/4` res y corregido `pow(x, 2.0)` → `x * x` en GLSL.
  * Script reproducible `./scripts/build_mac.sh` (`--regen`, `--clean`).
* [x] **Etapa 4.6 — Cinta de instrucciones Glassmorphism + Selector de efectos/opciones (`wOptions`) renovado (`fino/duel/fino_mensajes.inc`, `fino/ui/fino_menus.cpp`):**
  * Reubicada la cinta de instrucciones (`DibujarCartel`) arriba-centro debajo del hexágono de Turno con cápsula Glassmorphism GPU (`PanelVidrio`), indicador dorado pulsante y supresión automática cuando hay un modal de selección/pregunta abierto (nunca más tapa el texto de efectos ni duplica títulos).
  * Reemplazado el diálogo gris legacy `wOptions` por un modal Glassmorphism bilingüe (`EN/ES`) con tarjetas multilínea `PillSDF` (sin textos cortados), cabecera con miniatura de la carta si tiene múltiples efectos, scroll arrastrable, atajos `1–9` / `↑↓` / `Enter` / `Space` y botón `Cancelar [Esc]` cuando la selección es cancelable.
* [x] **Etapa 4.7 — Piedras 3D de Fase (`DP/SP/M1/BP/M2/EP`) retocadas + Tooltips Glassmorphism 2D bilingües (`fino/duel/fino_anim2.inc`):**
  * Conservadas en perspectiva 3D incrustadas sobre el borde derecho del tablero (captando Bloom real del duelo) con riel de progreso energético 3D entre fases, colores semánticos por fase (`DP` cian, `SP` índigo, `M1` oro, `BP` carmesí, `M2` ámbar, `EP` violeta), diferenciación clara de turno tuyo/rival y estados (actual, clicable disponible con pulso suave y hover reactivo, completada, bloqueada), texto de alto contraste y sonido táctil al pulsar.
  * Añadido tooltip flotante Glassmorphism 2D (`DibujarTooltipFases`) a la izquierda de cada piedra al pasar el cursor (en cualquiera de las 6 fases), bilingüe `EN/ES`, con chip de estado contextual (`Fase actual`, `Clic para pasar`, `Completada`, `Turno rival`, `Sin batalla T1`, `No disponible`) y explicación didáctica para novatos, con supresión automática si hay modales o paneles abiertos.
* [x] **Etapa 5.1 — Chat flotante de duelo estilo League of Legends (`fino/ui/fino_duel_panels.cpp`, `fino/duel/fino_anim.inc`, `drawing.cpp`):**
  * Chat flotante Glassmorphism siempre activo por defecto en la esquina inferior izquierda (debajo del panel de carta, sin solapar la mano), **movible** arrastrando la cabecera (doble clic restaura posición/tamaño), **redimensionable** desde esquina superior-derecha e inferior-derecha, y con **auto-fade estilo LoL** en reposo (los mensajes recientes flotan con fondo sutil durante 9s + 2.5s de fade y todo el marco Glassmorphism se ilumina al pasar el cursor o pulsar `Enter`).
  * El botón **Chat** del dock derecho ahora alterna visibilidad (mostrar/ocultar) en vez de abrir `wInfos` legacy, y la tecla **`Enter`** abre y enfoca la caja de escritura Glassmorphism (con Unicode completo, cursor parpadeante, flechas, `Ctrl+V`/`Ctrl+A`, `Esc` para cancelar y envío nativo `CTOS_CHAT`) sin interferir con modales (`wQuery`, `wOptions`, `wMessage`) ni atajos del tablero. Suprimidas las franjas negras viejas en duelo (`drawing.cpp`).
* [x] **Etapa 5.2 — Duel Log estilo Master Duel** (`fino_duel_panels.cpp`, API `Log*` en `fino_fx.h` alimentada desde `duelclient.cpp`/`AddLog`).
* [x] **Etapa 5.3 — Ajustes rápidos de duelo** (drawer con interruptores/sliders sobre los controles reales de `tabSettings`; ya no se usa `wInfos` en duelo).
* [x] **Etapa 6 — Menú Global de Ajustes Glassmorphism + Visuales GPU Ultra (`fino/ui/fino_settings.cpp`, `game_config.inl`, `game.cpp`, `fino_fx.cpp`, `fino_carta3d.inc`, `fino_inspeccion.inc`, `fino_selector.inc`, `fino_home.cpp`):**
  * Reemplazo visual completo de `gSettings.window` en toda la app (Menú Principal, Deck Builder, Servidores, Sala y Duelo) por un modal Glassmorphism bilingüe (`EN/ES`) con barra lateral de 6 categorías (**Visuales Ultra**, **Cliente**, **Duelo**, **Audio**, **Gráficos**, **Sistema**), interruptores pill animados, sliders en vivo, dropdowns flotantes con scroll, steppers/inputs numéricos, presets de FPS (`60 / 120 / 144 / Ilimitado`), chips `Reinicio` y guardado automático en `system.conf`.
  * 3 opciones persistidas de **Visuales GPU Ultra** conectadas en vivo al motor gráfico: **Bloom de duelo** (toggle + intensidad `0–100%`), **Efecto 3D / foil en cartas** (toggle + intensidad `0–100%`) y **Glassmorphism con blur real** (toggle con fallback limpio a paneles sólidos).
* [x] **Etapa 6.5 — Pulido UX de Duelo y macOS (`fino/ui/fino_menus.cpp`, `fino/ui/fino_duel_panels.cpp`, `osx_menu.h/.mm`, `utils_gui.h/.cpp`, `game.cpp`, `event_handler.cpp`):**
  * Modal Glassmorphism para **Guardar Repetición / Archivo (`wFileSave`)** con input Unicode, selección rápida, validación de caracteres de nombre, `Enter` para guardar y `Esc` para cancelar.
  * Botón destacado **Cancelar / Terminar (`btnCancelOrFinish`)** reubicado abajo-centro justo encima de la mano con halo semántico (carmesí para *No encadenar/Cancelar*, esmeralda para *Terminar selección*), chip `[Esc]` y atajo `Esc`/`Del` en cualquier selección cancelable.
  * **Chat flotante** compactado en la esquina inferior izquierda (`nw=0.194, nh=0.184`, mínimos `166×90`) estrictamente debajo del panel de carta y a la izquierda del Extra Deck.
  * **Fix definitivo del cursor I-Beam (`I`) pegado:** `GUIUtils::SyncCursor` + `EDOPRO_SyncCursor` en `osx_menu.mm` sincronizan cada frame Irrlicht + AppKit (`NSCursor`) cuando no hay ningún `EGUIET_EDIT_BOX` visible en pantalla bajo el puntero.
* [x] **Etapa 6.6 — Fix de renderizado en Deck Builder al maximizar + Unificación visual Glassmorphism/PillSDF en Deck Builder y Servidores (`image_manager.cpp`, `fino_shaders.cpp`, `fino_fx.cpp`, `fino/ui/fino_deck.cpp`, `fino/ui/fino_servers.cpp`):**
  * Corregido el bug de cartas deformadas/corruptas al maximizar la ventana en Deck Builder: `ImageManager::ClearTexture` ahora limpia `g_imgCache`/`g_txrCache` y valida dimensiones en `guiScalingResizeCached`; además `DibujarCartaGrid` renderiza cartas e íconos de banlist directo en GPU con `Quad4` + clipping UV exacto (y `DrawGlassPanel` restaura `IdentityMaterial`).
  * Actualizado `PintarPillRect` a `PillSDF` redondeado anti-aliased y unificados ambos módulos (tarjetas de sala, badges, cabeceras de sección, contadores `×N`, dropdowns, tooltips e inputs) con el lenguaje visual del Menú Principal y el Modal de Ajustes.
* [x] **Etapa 7 — Resaltador de palabras clave + tooltips Glassmorphism en descripciones de cartas (`fino/ui/fino_card_text.cpp`, `fino/fino_internal.h`, `fino/fino_fx.cpp`, `fino/ui/fino_deck.cpp`, `fino/ui/fino_menus.cpp`, `fino/ui/fino_settings.cpp`, `fino/duel/fino_inspeccion.inc`, `game_config.inl`):**
  * Glosario curado de 35 conceptos clave de Yu-Gi-Oh! en 6 categorías semánticas (Velocidad/ritmo en oro, Interrupción en carmesí suave, Acción/costo en cian, Protección en esmeralda, Invocación en lavanda y Zona/estado en ámbar) con reconocimiento bilingüe tolerante a tildes (`EN` y `ES`), coincidencia por frase más larga y soporte multi-línea agrupado al envolver texto.
  * Integrado en los 3 lectores de cartas (Panel izquierdo de Duelo, Carta de reacción `wQuery` e Inspector del Editor de Mazos) con realce sutil al pasar el ratón y tooltip flotante Glassmorphism (`PanelVidrio` + chip de categoría `PillSDF`) con posicionamiento inteligente en 4 lados para nunca tapar el texto que se está leyendo ni salirse de pantalla.
  * Interruptor persistido `ultra_card_keywords` (activado por defecto) en **Ajustes → Visuales Ultra** con aplicación en vivo y soporte en *Restaurar valores Ultra por defecto*.
* [x] **Etapa 8 — Fluidez nativa macOS: VSync real por hardware, detección ProMotion/alta tasa y frame-pacing preciso (`osx_menu.h/.mm`, `utils_gui.cpp`, `game.cpp`, `fino/ui/fino_settings.cpp`):**
  * Corregido el bug raíz de Irrlicht 1.9 en macOS (`CNSOGLManager::swapInterval` era un no-op `ret`): añadido `EDOPRO_SetSwapInterval` sobre `NSOpenGLCPSwapInterval` conectado en `CreateDevice`, `ToggleSwapInterval` y `MainLoop`, eliminando el desactivado forzado de VSync en `utils_gui.cpp`.
  * Añadidos `EDOPRO_GetDisplayRefreshRate` (AppKit `NSScreen.maximumFramesPerSecond` + fallback CoreGraphics, con actualización automática al arrastrar entre monitores 60/120/144 Hz) y `EDOPRO_GetWindowVisibilityState` (`NSWindowOcclusionStateVisible`, minimizada/oculta, desenfocada).
  * Reemplazado el bucle legacy de `sleep_for(1ms)` y la emulación fija a 60 FPS en `game.cpp` por un frame-pacer multiplataforma de alta precisión (`std::chrono::steady_clock` + `sleep_until` con margen de 1.2 ms), sin luchar contra hardware VSync, con respaldo automático si el swap no bloquea y ahorro automático en segundo plano (15–20 FPS minimizada/ocluida, 30 FPS en menús sin foco).
  * En **Ajustes → Gráficos** se muestra la tasa nativa detectada en vivo (`60/120/144 Hz`) en la fila de VSync.
* [x] **Etapa 9 — Deuda técnica y modularización completa de `fino/` (`fino_internal.h`, `fino_fx.cpp`, `fino/ui/*.cpp`, `fino/duel/*.cpp`):**
  * Eliminados los 3 warnings residuales en `fino_fx.cpp` (`driver`, `t_captura_base`, `seg`) logrando **0 warnings** en los ~21,200 renglones de `codigo/gframe/fino/`.
  * Dividido el monolito `fino_duel_panels.cpp` (2,358 líneas) en 3 unidades independientes: `ui/fino_chat.cpp`, `ui/fino_duel_log.cpp` y `ui/fino_quick_settings.cpp`.
  * Promovidos **todos los 9 archivos `.inc`** (`ui/fino_selector.cpp` y `duel/fino_{carta3d,inspeccion,anim,anim2,efectos,peligros,principios,mensajes}.cpp`) a unidades `.cpp` independientes con API interna encapsulada en `fino_internal.h` (cero `.inc` restantes, compilaciones incrementales paralelas rápidas).
* [x] **Etapa 10 — Shaders GPU de efectos de duelo (`fino/shaders/fino_shaders{,_glsl}.h`, `fino/shaders/fino_shaders.cpp`, `fino/duel/fino_anim2.cpp`, `fino/duel/fino_anim.cpp`, `fino/duel/fino_efectos.cpp`, `fino/fino_fx.cpp`, `fino/ui/fino_settings.cpp`, `game.cpp`, `game_config.inl`):**
  * **`card_dissolve`:** disolución energética procedural (ruido FBM 3 octavas + distorsión térmica en UV + esquinas SDF + núcleo incandescente que alimenta el Bloom real) en 1 pasada GPU al destruir cartas en campo, diferenciando fuego oro/naranja al Cementerio vs plasma violeta/cian al Destierro (con fallback CPU intacto).
  * **`shockwave`:** onda expansiva en espacio de pantalla dentro de `ProcessScenePostFX` con refracción radial en lente S, aberración cromática RGB y cresta luminosa (preservando MSAA 4x fuera del anillo), disparada al impactar invocaciones Boss/Extra Deck y ataques fuertes (`3000+` ATK o ataques directos).
  * **`duel_bg`:** arena animada en GPU *midnight-obsidian* con retícula en perspectiva, corrientes nebulosas y motas sutiles reactivas al turno activo (zafiro/oro en tu turno, índigo/carmesí en turno rival, pulso cálido en Battle Phase), alternable desde el botón de fondo del dock junto a los fondos estáticos y el clásico.
  * Interruptor persistido `ultra_duel_vfx` (activado por defecto) en **Ajustes → Visuales Ultra**.
* [x] **Etapa 10.2 — Barra de navegación Glassmorphism + scroll horizontal nativo macOS en el selector de cartas (`fino/ui/fino_selector.cpp`, `fino/duel/fino_anim.cpp`, `fino/fino_internal.h`, `osx_menu.h/.mm`):**
  * Rediseñada la barra de desplazamiento de `wCardSelect` / `wCardDisplay` (Extra Deck, Cementerio, Mano, Destierro, etc.) como cápsula Glassmorphism obsidian (`PanelVidrio`), ocultando la barra gris legacy de Irrlicht, con botones flecha `PillSDF` con estados hover/disabled, riel hundido redondeado, pastilla dorada luminosa con micro-líneas de agarre, chip contador de rango (`1-5 / 15`) de ancho estable y bandeja obsidian con indicadores sutiles de desbordamiento lateral.
  * Captura nativa de scroll horizontal en macOS (`EDOPRO_InstallScrollHook` en `osx_menu.mm` interceptando `nextEventMatchingMask:` para leer `scrollingDeltaX` que Irrlicht 1.9 descarta cuando `scrollingDeltaY == 0`), soportando gesto horizontal de dos dedos en trackpad/Magic Mouse con inercia natural, `Shift + rueda`, rueda vertical suave/por pasos (Windows, Linux y ratón en macOS con rueda sola, `Ctrl + rueda` o `Shift + rueda`), teclas `←`/`→`/`Home`/`End` y cierre/cancelación segura con `Esc`.
* [x] **Etapa 10.5 — Retoque de Barras de Vida (LP) + fix de tooltips heredados (`fino/fino_fx.cpp`, `event_handler.cpp`):**
  * Eliminados los hitboxes fantasma de las barras legacy del centro superior (`Resize(327..630)` y `Resize(689..991)` en `event_handler.cpp`) que mostraban tooltips heredados de Irrlicht al pasar el cursor por la parte superior vacía del duelo.
  * Refinadas las placas de LP en `DrawLP()` con cápsulas obsidian redondeadas (`PillSDF`), barra de vida redondeada con **estela retardada de daño** (pausa breve + drenaje suave), coloración semántica dinámica (normal/alerta/pulso crítico `≤ 25%`/destello esmeralda de curación), recorte limpio de nombres largos, micro-badge `FX N` para efectos persistentes activos, cápsula de contraste en los deltas flotantes (`-1500`/`+1000`) y traducciones bilingües `TURN/TURNO` y `WAITING/ESPERANDO`.
  * Añadido **tooltip Glassmorphism (`DibujarTooltipLP` en `DrawHUD`)** al pasar el cursor sobre las placas reales de LP (rol `YOU/TÚ` o `OPPONENT/RIVAL` o `P1/P2` en repeticiones/espectador, nombre completo, equipo en Tag/Relay, LP exacto con porcentaje, reloj de turno y lista envuelta de efectos persistentes `player_desc_hints`).
* [x] **Etapa 10.6 — Limpieza visual (sin tarjetas sobrantes en daño flotante y acciones de carta) + script `scripts/release_mac.sh` (`fino/fino_fx.cpp`, `fino/ui/fino_menus.cpp`, `scripts/release_mac.sh`):**
  * Eliminada la cápsula `PillSDF` alrededor del número flotante de daño/curación (`-1500` / `+1000`) en `DrawLP()`, dejando tipografía limpia con doble sombra y resplandor radial sutil directo en pantalla.
  * Eliminada la bandeja externa `PanelVidrio` y las cajas de etiqueta en el menú flotante al tocar una carta (`wCmdMenu` en `fino_menus.cpp`), dejando solo botones flotantes limpios con texto nítido con sombra debajo del ícono y el tooltip inteligente intacto.
  * Creado `scripts/release_mac.sh` (`--version`, `--skip-build`, `--regen`, `--clean`, `--no-repos`) que compila, limpia `pics`/`replay`/`screenshots`/`deck`/`.DS_Store`, sanitiza `config/system.conf`, firma `EDOPro.app`, incluye `README_MACOS.txt` y empaqueta el `.zip` + `.sha256` en `releases/`.
* [x] **Etapa 11 — Lobby / Sala de Espera (`wHostPrepare`) + Modal de Contraseña (`wRoomPassword`) (`fino/ui/fino_lobby.cpp`, `fino_fx.h`, `game.cpp`, `menu_handler.cpp`, `drawing.cpp`, `event_handler.cpp`):**
  * Reemplazadas las ventanas grises legacy `wHostPrepare`/`wHostPrepareL`/`wHostPrepareR`/`wChat` por una sala de espera moderna en 2 columnas (bilingüe `EN/ES`): barra superior con `← Salir`, formato (`1v1`/`2v2 Tag`/`Relay`/`Bo3`), espectadores, cambio de rol (`Duelista`/`Espectar`) y acceso rápido a Ajustes; columna izquierda con lista limpia de Equipo 1 vs Equipo 2 (avatar inicial, estado `Listo`/`Pendiente`, botón `×` de expulsión para el anfitrión, cambio de puesto en Tag/Relay), selector de mazo desplegable con búsqueda instantánea en vivo y botones principales (`¡Listo!`, `Quitar Listo`, `Iniciar Duelo`, `Bot IA` en LAN); columna derecha con Reglas de la Sala (incluyendo tipos prohibidos y reglas custom) y Chat de Sala integrado (`CTOS_CHAT`, Unicode, `Ctrl+V`, scroll).
  * Reemplazado el diálogo gris legacy `wRoomPassword` por un modal Glassmorphism centrado con input Unicode enmascarado (`••••`), toggle `Ver/Ocultar`, `Ctrl+V`/`Ctrl+A`, `Enter` para entrar y `Esc` para cancelar.
* [x] **Etapa 12A — Animación 3D cinematográfica de Ataque y Recibir Ataque estilo Master Duel (`fino/fino_fx.h`, `fino/fino_fx.cpp`, `fino/duel/fino_inspeccion.cpp`, `drawing.cpp`):**
  * **Cámara dinámica 3D de combate (`Before3D` + `CalcularCamaraAtaque`):** zoom progresivo (`12–18%`), ángulo bajado en Z sobre el tablero, seguimiento al punto de impacto, ligero *Dutch roll* y retroceso de cámara al recibir un ataque directo, sincronizada en el mismo frame vía `updateAbsolutePosition()` + `render()`.
  * **Fijación 3D + Embestida con estela de fantasmas 3D (`AtaqueTransform` + `AtaqueFantasmaTransform`):** eliminado el antiguo retraso muerto de 400 ms y la flecha amarilla plana; reemplazado por retículo 3D contrarrotando en perspectiva sobre la casilla objetivo + rayo láser, levantamiento alto (`Z = 2.15–2.50`) con *bank* lateral 3D (`±25°`), *pitch* seguro frente a cámara (sin *backface-culling* en ninguno de los dos bandos), embestida en arco curvo lateral con 3 fantasmas 3D translúcidos (`depthWrite = false`) y cinta luminosa 3D.
  * **Impacto y Reacción 3D del Defensor:** hit-stop físico de 75 ms, anillo expansivo 3D sobre el plano del tablero, tajo diagonal gigante (`38–62%` altura, doble cruz `×` en `2500+` ATK o ataque directo), chispas direccionales, shockwave GPU, **lanzamiento 3D contundente de la carta atacada** (empuje, salto en Z, giro y *pitch* hacia cámara respetando cartas boca abajo) y embestida del rival hacia tu cámara + viñeta carmesí en ataques directos.
* [x] **Importador nativo de mazos en el Deck Builder (`fino/ui/fino_deck.cpp`, `osx_menu.h/.mm`, `game.cpp`):**
  * Nuevo botón directo **`Importar` / `Import`** en la barra superior del Editor de Mazos (junto a `Guardar`, con tooltip Glassmorphism bilingüe y `fpsCounter` reubicado sin solapamiento).
  * Abre el explorador de archivos nativo del sistema (`NSOpenPanel` + `NSOpenSavePanelDelegate` en macOS, `GetOpenFileNameW` en Windows, `zenity` en Linux) filtrado exclusivamente a **`.ydk`** y **`.ydke`** con selección múltiple.
  * Importa uno o varios mazos automáticamente dentro de `./deck/` con renombrado automático `Nombre (2)` en caso de colisión, refresca el selector de mazos, carga el mazo importado en el editor y muestra confirmación en toast.
* [x] **Etapa 12B — Pack de SFX táctiles de duelo y UI estilo Master Duel (`EDOPro-Fino/sound/fino/ultra/`, `fino/duel/fino_anim2.cpp`, `fino/fino_fx.h`, `fino/fino_fx.cpp`, `fino/ui/fino_{menus,selector,deck,home,settings,quick_settings}.cpp`, `fino/duel/fino_anim.cpp`, `event_handler.cpp`, `deck_con.cpp`, `game_config.inl`, `scripts/release_mac.sh`):**
  * Descargados 16 archivos SFX profesionales CC0 1.0 desde los packs oficiales de estudio de **Kenney** (*Interface Sounds*, *Casino Audio*, *RPG Audio*, *Impact Sounds*), recortados sin silencio inicial (latencia `0 ms`) y balanceados en ganancia respecto a los efectos de `sound/fino/momentos/`, con `CREDITS.txt` CC0 1.0.
  * Helper `SonidoUltra(clave, cooldownMs)` con debounce por clave, auto-rotación sin repetición consecutiva de variantes (`card_hover_1..3`, `card_place_1..2`) e interruptor persistido `ultra_ui_sfx` en **Ajustes → Audio**.
  * Conectado a: roce de cartas en mano/tablero/selector 3D/Deck Builder (`card_hover`), apertura y hover del menú de acciones (`menu_open`/`ui_hover`/`action_select`), alerta cristalina al abrir ventanas de reacción/cadena (`wQuery`/`wOptions` → `chain_prompt`), selección de objetivos/tributos/zonas (`action_select`/`card_place`/`ui_cancel`), embestida e impacto sincronizados en la animación 3D de ataque (`attack_whoosh`/`attack_impact`/`attack_heavy`), switches táctiles en Ajustes y acciones del Editor de Mazos (`card_place`/`card_remove`/`ui_confirm`).
* [x] **Etapa 13A — VFX 3D/GPU de Invocaciones Extra Deck y Boss (`fino/shaders/fino_shaders{,_glsl}.h`, `fino/shaders/fino_shaders.cpp`, `fino/fino_fx.cpp`):**
  * **Shader GPU `summon_vfx` (1 pasada GLSL 1.20 / GLES2 1.00):** fondos procedurales diferenciados por mecánica detrás de la carta Boss — **Fusión** (doble vórtice espiral púrpura/cian), **Sincro** (3 anillos esmeralda 3D inclinados + pilar estelar ascendente), **Xyz** (galaxia cósmica + anillos dorados Overlay orbitando), **Link** (matriz hexagonal cian + 8 ejes radiales de enlace), **Ritual** (doble sello mágico rúnico azul zafiro + llamas místicas) y **Boss/Sacrificio** (rayos imperiales dorados + halo solar).
  * **Carta Boss en 3D real con foil GPU (`DibujarCarta3D`):** reemplaza el quad 2D plano por presentación 3D con giro heroico de entrada, foil holográfico por mecánica y anticipación 3D antes de caer; incluidos todos los monstruos **Ritual** en la animación grande.
  * **Portal 3D en el tablero + Cámara de impacto (`DibujarPortalInvocacion3D` + `CalcularCamaraInvocacion`):** anillos contrarrotantes y columna vertical sobre la zona destino antes de caer, zoom suave de cámara al caer e impacto con doble anillo expansivo 3D en el plano del tablero + shockwave GPU + franja bilingüe teñida por mecánica.
* [ ] **Próximas etapas candidatas:**
  * **Etapa 13B — VFX 3D/GPU de Activaciones, Cadenas (Chain Link 3D en tablero) y Negaciones** estilo Master Duel.
  * **Etapa 13C — Portales 3D de Cementerio/Destierro, banners de Turno/Fase y remate de 0 LP.**
  * Modales de duelo restantes (marco de `wCardSelect`/`wCardDisplay`, `wPosSelect`, `wFTSelect`, `wMessage` y anuncios `wAN*`).
  * Camino post-OpenGL: Irrlicht + ANGLE (`EDT_OGLES2` → Metal/D3D11) vs migración progresiva hacia `SDL3 (SDL_GPU)`.

<p align="center"><img src="logo.png" width="160" alt="EDOPro Ultra"></p>

<h1 align="center">EDOPro Ultra</h1>

<p align="center">
  Simulador de duelos de Yu-Gi-Oh! basado en <strong>Project Ignis: EDOPro</strong> y <strong>EDOPro Fino</strong>, con interfaz moderna estilo Master Duel, soporte nativo para <strong>Windows</strong> y <strong>macOS (Retina HiDPI)</strong>, cartas 3D con efecto foil, Editor de Mazos y Buscador de Servidores rediseñados, animaciones, música y descarga automática de cartas en HD.
</p>

---

## Tabla de contenidos

- [Requisitos del sistema](#requisitos-del-sistema)
- [Instalación en Windows (paso a paso)](#instalación-en-windows-paso-a-paso)
- [Instalación en macOS (paso a paso)](#instalación-en-macos-paso-a-paso)
- [Primer inicio y configuración](#primer-inicio-y-configuración)
- [Cómo actualizar sin perder tus datos](#cómo-actualizar-sin-perder-tus-datos)
- [Jugar en línea, con amigos y contra la IA](#jugar-en-línea-con-amigos-y-contra-la-ia)
- [Atajos útiles en duelo](#atajos-útiles-en-duelo)
- [Solución de problemas frecuentes](#solución-de-problemas-frecuentes)
- [Compilar desde el código fuente (desarrolladores)](#compilar-desde-el-código-fuente-desarrolladores)
- [Licencia y créditos](#licencia-y-créditos)

---

## Requisitos del sistema

### Para jugar

| Componente | Windows | macOS |
| :--- | :--- | :--- |
| **Sistema operativo** | Windows 10 / 11 (compatible con Windows 7 / 8 / 8.1) | macOS 11 Big Sur o superior (recomendado) |
| **Arquitectura** | 64 bits (`x64`) o 32 bits (`x86`) | Apple Silicon (`M1 / M2 / M3 / M4`) nativo *(Intel `x86_64` según paquete disponible en Releases)* |
| **Gráficos** | GPU compatible con OpenGL 2.1+ o Direct3D 9 | OpenGL nativo de macOS (con soporte Retina HiDPI 2x) |
| **Memoria RAM** | 1 GB libre mínimo (2 GB+ recomendado) | 1 GB libre mínimo (2 GB+ recomendado) |
| **Espacio en disco** | ~600 MB base · 1.5–3 GB recomendados para caché de imágenes HD | ~600 MB base · 1.5–3 GB recomendados para caché de imágenes HD |
| **Conexión a Internet** | Necesaria en el primer inicio (sincronización de cartas/banlists e imágenes) y para jugar online | Necesaria en el primer inicio (sincronización de cartas/banlists e imágenes) y para jugar online |
| **Dependencias extra** | **Ninguna** para jugar online (las librerías C++ vienen integradas) | **Ninguna** para jugar online o probar manos |
| **IA Offline (WindBot)** | **.NET Framework 4.0+** *(ya viene incluido en Windows 10 y 11)* | **[Mono](https://www.mono-project.com/download/stable/#download-mac)** *(solo si quieres jugar contra bots offline)* |

> **Nota sobre imágenes de cartas:** El juego descarga automáticamente las imágenes en HD desde YGOPRODeck a medida que navegas o juegas (y las guarda en caché dentro de `pics/`), por lo que la descarga inicial es ligera (~500 MB) en lugar de obligarte a bajar varios gigabytes de golpe.

---

## Instalación en Windows (paso a paso)

### Paso 1: Descargar el paquete
1. Entra a la sección de **[Descargas (Releases)](../../releases/latest)**.
2. Descarga el archivo correspondiente a Windows (por ejemplo, `EDOPro-Ultra-Windows.zip` o, si el release incluye instalador dividido, descarga **todos** los archivos `.exe` y `.bin` en la misma carpeta).

### Paso 2: Extraer / Instalar en una carpeta con permisos
1. Haz clic derecho sobre el `.zip` → **Extraer todo...** (o usa 7-Zip / WinRAR).
2. Coloca la carpeta resultante `EDOPro-Ultra` en una ruta **con permisos de escritura**, por ejemplo:
   - `C:\Juegos\EDOPro-Ultra`
   - `C:\Users\<TuUsuario>\EDOPro-Ultra`

> **Importante:** **No** instales ni descomprimas el juego dentro de `C:\Program Files`, `C:\Program Files (x86)`, `Descargas` ni en carpetas sincronizadas con OneDrive/Google Drive. El simulador necesita permiso de escritura directo para guardar mazos, repeticiones, imágenes de cartas y actualizaciones de scripts.

### Paso 3: Abrir el juego
1. Entra en la carpeta `EDOPro-Ultra` y ejecuta el cliente (`EDOPro.exe` / `ygoprodll.exe`).
2. *(Opcional)* Haz clic derecho sobre el ejecutable → **Enviar a → Escritorio (crear acceso directo)** para abrirlo fácilmente.

### Paso 4: Si aparece el aviso de Windows SmartScreen
Si Windows muestra *"Windows protegió su PC"*:
1. Haz clic en **Más información**.
2. Presiona **Ejecutar de todas formas**.

> Esto ocurre únicamente porque el ejecutable es un proyecto comunitario open-source sin certificado comercial de firma de código.

---

## Instalación en macOS (paso a paso)

### Paso 1: Descargar el paquete
1. Entra a la sección de **[Descargas (Releases)](../../releases/latest)**.
2. Descarga el paquete para macOS correspondiente a tu equipo (por ejemplo, `EDOPro-Ultra-macOS-arm64.zip` para Mac con chip Apple Silicon M1/M2/M3/M4, o la versión Universal si está disponible).

### Paso 2: Descomprimir manteniendo la carpeta completa
1. Haz doble clic en el archivo `.zip` descargado para extraer la carpeta `EDOPro-Ultra`.
2. Mueve la **carpeta completa** `EDOPro-Ultra` a una ubicación permanente, por ejemplo:
   - `/Users/<TuUsuario>/Games/EDOPro-Ultra` o `/Users/<TuUsuario>/Applications/EDOPro-Ultra`

> **Muy importante en macOS:** **NO saques `EDOPro.app` fuera de la carpeta `EDOPro-Ultra`** ni la arrastres sola a `/Applications`. El cliente necesita tener a su lado `libocgcore.dylib`, `config/`, `textures/`, `sound/`, `script/` y `expansions/` para arrancar correctamente.

### Paso 3: Autorizar la app (Gatekeeper de macOS)
Como la aplicación no está notarizada por Apple, al descargarla de Internet macOS puede mostrar el aviso *"EDOPro está dañado y no se puede abrir"* o *"No se puede verificar el desarrollador"*.

Para solucionarlo en 10 segundos:
1. Abre la aplicación **Terminal** (puedes buscarla con `Cmd + Espacio`).
2. Escribe el siguiente comando (ajusta la ruta si pusiste la carpeta en otro lugar) y presiona `Enter`:
   ```bash
   xattr -cr /ruta/a/tu/carpeta/EDOPro-Ultra
   ```
   *(Tip: escribe `xattr -cr ` con un espacio al final, arrastra la carpeta `EDOPro-Ultra` desde Finder dentro de la Terminal y presiona `Enter`.)*
3. Ahora haz doble clic en `EDOPro.app` dentro de `EDOPro-Ultra` para abrir el juego.

*Alternativa sin Terminal:* Haz **clic derecho** en `EDOPro.app` → **Abrir** → **Abrir**. Si macOS aún lo bloquea, ve a **Configuración del Sistema → Privacidad y seguridad**, baja hasta la sección Seguridad y haz clic en **Abrir de todas formas**.

### Paso 4 (Opcional): Acceso directo en Aplicaciones / Spotlight
Si quieres abrir el juego desde Launchpad, Spotlight o la carpeta Aplicaciones sin mover `EDOPro.app` de su carpeta:
```bash
ln -s /ruta/a/tu/carpeta/EDOPro-Ultra/EDOPro.app "/Applications/EDOPro Ultra.app"
```

### Paso 5 (Opcional): Activar duelos contra la IA (WindBot) en macOS
WindBot es un programa `.NET` y requiere **Mono** en macOS:
1. Descarga e instala **Mono** desde el sitio oficial: [mono-project.com/download/stable/#download-mac](https://www.mono-project.com/download/stable/#download-mac).
2. Reinicia `EDOPro.app`. El cliente ya está preconfigurado (`config/configs.json`) para detectar Mono automáticamente.

*(Si solo vas a jugar online, en LAN con amigos o usar Hand Test en el Deck Builder, puedes omitir este paso.)*

---

## Primer inicio y configuración

1. **Sincronización inicial:** La primera vez que abras el juego, se conectará a los repositorios oficiales de Project Ignis (`DeltaBagooska`, `LFLists` y `Puzzles`) para descargar las cartas, scripts y banlists más recientes. Espera unos segundos hasta que desaparezca el indicador de actualización.
2. **Idioma:** Puedes cambiar entre **Español**, **English** (y otros idiomas) desde el menú de configuración. El Deck Builder y el Buscador de Servidores detectan automáticamente ES/EN.
3. **Imágenes HD:** Al abrir el Editor de Mazos o iniciar un duelo, las imágenes de las cartas se descargan automáticamente en segundo plano y quedan guardadas en `pics/` para futuros duelos.
4. **Audio y pantalla:** Puedes ajustar volumen de música/efectos, pantalla completa (`F11` en Windows / `Ctrl + Cmd + F` en macOS) y escala desde la configuración.

---

## Cómo actualizar sin perder tus datos

Cuando salga una nueva versión en **[Releases](../../releases/latest)**:

1. **Cierra completamente el juego.**
2. Descarga el nuevo paquete (o el parche de actualización, si está disponible).
3. Copia/reemplaza los archivos del cliente sobre tu carpeta actual de `EDOPro-Ultra`.
4. **Qué archivos guardan tus datos personales** (haz una copia de seguridad antes si quieres estar 100% seguro):
   - `deck/` → Tus mazos guardados (`.ydk`).
   - `replay/` → Tus repeticiones (`.yrpX`).
   - `config/system.conf` y `config/user_configs.json` → Tu apodo, ajustes y preferencias.
   - `pics/` → Imágenes de cartas ya descargadas en caché.

> En **macOS**, tras reemplazar `EDOPro.app`, vuelve a ejecutar `xattr -cr /ruta/a/EDOPro-Ultra` si macOS bloquea el binario nuevo.

---

## Jugar en línea, con amigos y contra la IA

- **Servidores públicos:** Entra a **Servidores**, elige región (`EU Central`, `US West`, `Asia Central`), usa los filtros en vivo y haz doble clic en una sala (o crea la tuya con **+ Crear Sala**).
- **Con amigos en LAN / VPN:** Entra a **LAN + AI → Host** para crear una sala privada y comparte tu IP con tus amigos. Si no están en la misma red local, pueden usar **ZeroTier**, **Tailscale** o **Radmin VPN** (Windows).
- **Contra la IA (WindBot):** Entra a **LAN + AI** y selecciona un bot disponible (requiere `.NET Framework 4+` en Windows o `Mono` en macOS).

---

## Atajos útiles en duelo

| Tecla / Acción | Función |
| :--- | :--- |
| `Space` / `Enter` | Aceptar efecto / responder **Sí** en diálogos de reacción |
| `Delete` / `Backspace` / `Esc` | Rechazar efecto / responder **No** / cancelar cadena activa |
| `Rueda del ratón` / `Trackpad` | Scroll suave en descripciones de cartas |
| Mantener `A` o clic izquierdo | Forzar pausa en cada timing de cadena |
| Mantener `S` o clic derecho | Saltar timings automáticamente |
| `F1` – `F4` / `F5` – `F8` | Ver Cementerio, Desterradas, Extra Deck y Materiales Xyz (tuyos / del rival) |
| `F11` (Win) / `Ctrl + Cmd + F` (Mac) | Pantalla completa |

---

## Solución de problemas frecuentes

<details>
<summary><strong>macOS dice "EDOPro está dañado y no se puede abrir"</strong></summary>

No está dañado; es la cuarentena de Gatekeeper por no tener firma notarizada de Apple. Ejecuta en Terminal:
```bash
xattr -cr /ruta/a/EDOPro-Ultra
```
y vuelve a abrir `EDOPro.app`.
</details>

<details>
<summary><strong>El juego abre y se cierra al instante en macOS</strong></summary>

Verifica que `EDOPro.app` siga **dentro** de la carpeta `EDOPro-Ultra` junto a `libocgcore.dylib`, `config/` y `textures/`. Si moviste solo `EDOPro.app` a `/Applications`, devuélvela a su carpeta original.
</details>

<details>
<summary><strong>Windows no guarda mis mazos o no actualiza las cartas</strong></summary>

Mueve la carpeta del juego fuera de `C:\Program Files` o OneDrive hacia una ruta con permisos completos como `C:\Juegos\EDOPro-Ultra`.
</details>

<details>
<summary><strong>Las cartas salen sin imagen o tardan en cargar</strong></summary>

Asegúrate de tener conexión a Internet y que tu firewall/antivirus no bloquee el ejecutable del juego ni el acceso a `images.ygoprodeck.com` y `github.com`.
</details>

<details>
<summary><strong>WindBot (IA) no inicia en macOS</strong></summary>

Instala [Mono](https://www.mono-project.com/download/stable/#download-mac) y reinicia el juego. Verifica en Terminal que `mono --version` responda correctamente.
</details>

---

## Compilar desde el código fuente (desarrolladores)

El código fuente completo del cliente se encuentra en la carpeta [`codigo/`](codigo) (los módulos personalizados de la interfaz y efectos están en `codigo/gframe/fino_*`).

### Requisitos previos de compilación

#### En macOS
- **Xcode Command Line Tools:** `xcode-select --install`
- **Premake 5:** `brew install premake` (o mediante `codigo/travis/install-premake5.sh`)
- **p7zip:** `brew install p7zip` (para extraer el caché precompilado de dependencias `vcpkg`)
- **Dependencias (`vcpkg` cache):** descargar el paquete `installed_arm64-osx.7z` (Apple Silicon) o `installed_x64-osx.7z` (Intel) desde [`edo9300/edopro-vcpkg-cache`](https://github.com/edo9300/edopro-vcpkg-cache/releases/latest) dentro de `codigo/vcpkg2/`.

```bash
cd codigo
premake5 gmake2 \
  --architecture=arm64 \
  --no-core=true \
  --vcpkg-root=./vcpkg2 \
  --sound=miniaudio \
  --no-joystick=true
AR=ar make -C build -j$(sysctl -n hw.ncpu) config=release_arm64 ygoprodll
```

> **Tip para distribución (Releases en macOS):** Para que el binario funcione en versiones anteriores de macOS (y no solo en la versión donde se compiló), añade `-mmacosx-version-min=11.0` a `CXXFLAGS`/`LDFLAGS` y firma el bundle de forma ad-hoc con `codesign --force --deep --sign - EDOPro.app`.

#### En Windows
- **Visual Studio 2019 o 2022** con la carga de trabajo *Desarrollo para el escritorio con C++* (`msbuild`).
- **Premake 5** (`codigo/travis/install-premake5.sh`).
- **Dependencias (`vcpkg` cache):** `installed_x86-windows-static-vs2019.zip` (o equivalente) desde [`edo9300/edopro-vcpkg-cache`](https://github.com/edo9300/edopro-vcpkg-cache/releases/latest).
- **DirectX 9 SDK** (opcional; puedes omitirlo pasando `--no-direct3d`).

```bash
cd codigo
./premake5 vs2019 --no-core=true --sound=miniaudio,sfml --no-joystick=true
msbuild.exe -m -p:Configuration=Release -p:Platform=Win32 ./build/ygo.sln -t:ygoprodll
```

---

## Licencia y créditos

- Código fuente bajo licencia **GNU AGPL-3.0**, igual que [Project Ignis: EDOPro](https://github.com/edo9300/edopro).
- Basado en **EDOPro** (Project Ignis) y **EDOPro Fino**.
- Yu-Gi-Oh! es marca registrada de Konami / Shueisha. Este es un proyecto comunitario de fans sin fines de lucro.

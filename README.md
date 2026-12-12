<p align="center"><img src="logo.png" width="150" alt="EDOPro Ultra"></p>

<h1 align="center">EDOPro Ultra</h1>

<p align="center">
  Simulador de duelos de Yu-Gi-Oh! estilo Master Duel para <strong>Windows</strong> y <strong>macOS</strong>.<br>
  Descarga <strong>un solo archivo</strong>, descomprime y juega.
</p>

---

## Requisitos

| | Windows | macOS |
| :--- | :--- | :--- |
| **Sistema** | Windows 10 / 11 (o Windows 7/8) | macOS 11 o superior (Apple Silicon M1/M2/M3/M4) |
| **RAM** | 2 GB recomendados | 2 GB recomendados |
| **Espacio libre** | ~1 GB | ~1 GB |
| **Internet** | Sí (para bajar cartas/updates y jugar online) | Sí (para bajar cartas/updates y jugar online) |
| **Extras para jugar online** | Ninguno | Ninguno |
| **Extra solo para bots offline (IA)** | Ya incluido en Windows 10/11 (.NET 4) | Instalar [Mono](https://www.mono-project.com/download/stable/#download-mac) *(opcional)* |

---

## Instalar en Windows

1. Entra a **[Descargas (Releases)](../../releases/latest)** y baja **`EDOPro-Ultra-Windows.zip`**.
2. Descomprímelo en una carpeta normal, por ejemplo `C:\Juegos\EDOPro-Ultra`.
   > No lo metas dentro de `Archivos de Programa` ni en carpetas de OneDrive.
3. Entra a la carpeta y abre **`EDOPro.exe`**.
   > Si aparece *"Windows protegió su PC"*, haz clic en **Más información → Ejecutar de todas formas**.

La primera vez espera unos segundos a que termine de sincronizar las cartas y listo.

---

## Instalar en macOS

1. Entra a **[Descargas (Releases)](../../releases/latest)** y baja **`EDOPro-Ultra-macOS.zip`**.
2. Haz doble clic en el `.zip` para descomprimir la carpeta `EDOPro-Ultra`.
   > **Importante:** No saques `EDOPro.app` fuera de la carpeta `EDOPro-Ultra`; debe quedarse ahí junto a los demás archivos.
3. Como la app no está firmada por Apple, autorízala una sola vez:
   - Abre **Terminal** (`Cmd + Espacio` → escribe `Terminal`).
   - Escribe `xattr -cr ` (con un espacio al final), arrastra la carpeta `EDOPro-Ultra` adentro de la ventana de Terminal y presiona `Enter`.
4. Haz doble clic en **`EDOPro.app`** y a jugar.

*(Opcional: si quieres acceso directo en Aplicaciones sin mover la app, ejecuta `ln -s /ruta/a/EDOPro-Ultra/EDOPro.app "/Applications/EDOPro Ultra.app"`).*

---

## Jugar con amigos

- **Online (más fácil):** Entra a **Servidores**, elige un servidor (`EU Central` o `US West`), crea una sala con **+ Crear Sala** (puedes ponerle contraseña) y dile a tu amigo que entre.
- **LAN / VPN:** Entra a **LAN + AI → Host** y pasa tu IP (o usen ZeroTier / Radmin VPN).

---

## Actualizar sin perder tus mazos

Cuando salga una versión nueva en **[Releases](../../releases/latest)**:
1. Cierra el juego.
2. Baja el nuevo `.zip` y copia tus carpetas **`deck/`** (mazos) y **`replay/`** (repeticiones) a la nueva carpeta.

---

## Problemas comunes

<details>
<summary><strong>En Mac dice "EDOPro está dañado y no se puede abrir"</strong></summary>

No está dañado, es el bloqueo de macOS por descargar de Internet. Ejecuta en Terminal:
```bash
xattr -cr /ruta/a/EDOPro-Ultra
```
y vuelve a abrir `EDOPro.app`.
</details>

<details>
<summary><strong>En Mac abre y se cierra al instante</strong></summary>

Asegúrate de que `EDOPro.app` siga **dentro** de la carpeta `EDOPro-Ultra` (no la arrastres sola a Aplicaciones).
</details>

<details>
<summary><strong>En Windows no guarda mazos o da error al actualizar</strong></summary>

Mueve la carpeta fuera de `C:\Program Files` o OneDrive hacia una carpeta como `C:\Juegos\EDOPro-Ultra`.
</details>

<details>
<summary><strong>Los bots offline (IA) no abren en Mac</strong></summary>

Instala [Mono](https://www.mono-project.com/download/stable/#download-mac) y reinicia el juego. Para jugar contra personas no hace falta.
</details>

---

<details>
<summary><strong>Compilar desde el código fuente (desarrolladores)</strong></summary>

El código fuente está en [`codigo/`](codigo).

- **macOS:** Requiere Xcode Command Line Tools, `premake5` y el caché `vcpkg` (`arm64-osx`) en `codigo/vcpkg2/`.
  ```bash
  cd codigo
  premake5 gmake2 --architecture=arm64 --no-core=true --vcpkg-root=./vcpkg2 --sound=miniaudio --no-joystick=true
  AR=ar CFLAGS="-mmacosx-version-min=11.0" CXXFLAGS="-mmacosx-version-min=11.0" LDFLAGS="-mmacosx-version-min=11.0" \
    make -C build -j$(sysctl -n hw.ncpu) config=release_arm64 ygoprodll
  ```
- **Windows:** Requiere Visual Studio 2019/2022 (C++), `premake5.exe` y caché `vcpkg` de Windows.
  ```powershell
  cd codigo
  .\premake5.exe vs2022 --no-core=true --no-direct3d --sound=miniaudio,sfml --no-joystick=true
  msbuild.exe -m -p:Configuration=Release -p:Platform=Win32 .\build\ygo.sln -t:ygoprodll
  ```
</details>

---

Basado en [Project Ignis: EDOPro](https://github.com/edo9300/edopro) y EDOPro Fino (licencia **AGPL-3.0**). Yu-Gi-Oh! es marca registrada de Konami / Shueisha.

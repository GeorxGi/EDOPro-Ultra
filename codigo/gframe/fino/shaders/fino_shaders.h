#ifndef FINO_SHADERS_H
#define FINO_SHADERS_H

#include <irrlicht.h>

namespace ygo {
namespace fino {
namespace shaders {

// Parametros por dibujo para el shader unificado de carta 3D / foil en GPU.
struct CardParams {
	irr::core::matrix4 worldMat;
	irr::core::vector3df camPos{ 0.f, 0.f, 0.f };
	irr::core::vector3df lightPos{ 0.f, 0.f, -1.f };
	irr::core::vector3df normal{ 0.f, 0.f, -1.f };
	irr::core::vector3df tangentX{ 1.f, 0.f, 0.f };
	irr::core::vector3df tangentY{ 0.f, -1.f, 0.f };

	float screenWidth = 1024.f;
	float clipX0 = -1e9f;
	float clipX1 = 1e9f;
	float aspect = 1.4583f;

	float alpha = 1.f;
	float cornerRadius = 0.032f;
	float edgeSoftness = 0.004f;
	float alphaCutoff = 0.f; // > 0 para descartar esquinas en cartas 3D con ZWrite

	float holoIntensity = 0.f;
	float parallaxDepth = 0.034f;
	float timePhase = 0.f;
	float glareStrength = 1.f;

	float fresnelStrength = 0.22f;
	float bevelStrength = 0.30f;
	float foilTintMix = 0.f; // 0 = reflejo neutro, 1 = borde ligeramente iridiscente
	float hoverBoost = 0.f;  // 0..1 realce extra al pasar el raton
};

// Estilo visual de un panel con Glassmorphism GPU (blur Gaussiano del fondo + SDF redondeado).
struct GlassStyle {
	irr::video::SColor tintTop{ 176, 16, 20, 32 };
	irr::video::SColor tintBottom{ 204, 9, 12, 20 };
	irr::video::SColor borderColor{ 135, 212, 174, 82 };
	float cornerRadius = 10.f;      // radio de esquina en pixeles de pantalla
	float borderWidth = 1.25f;      // grosor del borde SDF en pixeles
	float highlightStrength = 0.85f;// reflejo especular superior estilo vidrio
	float blurMix = 1.0f;           // 1.0 = vidrio esmerilado con fondo difuminado, 0.0 = panel redondeado sin fondo
	float vibrancy = 1.18f;         // realce sutil de saturacion del fondo difuminado
	float alpha = 1.0f;             // opacidad global del panel (animaciones de entrada/salida)
};

// Inicializa (de forma perezosa) el shader de carta para el driver activo.
bool EnsureCardShader(irr::video::IVideoDriver* driver);

// Devuelve el E_MATERIAL_TYPE compilado del shader de carta, o -1 si no esta disponible.
irr::s32 GetCardMaterialType(irr::video::IVideoDriver* driver);

// Actualiza los uniforms activos antes del siguiente drawIndexedTriangleList / drawVertexPrimitiveList.
void SetCardParams(const CardParams& params);

// Configura un SMaterial listo para dibujar una carta con el shader GPU.
irr::video::SMaterial MakeCardMaterial(
	irr::video::IVideoDriver* driver,
	irr::video::ITexture* cardTex,
	irr::video::ITexture* foilTex,
	bool depthTest,
	bool depthWrite,
	bool backfaceCulling);

// ---------- Post-procesado GPU (Etapa 2): Blur Gaussiano + Bloom + Glassmorphism ----------

// Captura el backbuffer actual en GPU, genera el backdrop difuminado para Glassmorphism,
// aplica ondas expansivas GPU activas (si applyShockwaves == true) y, si applyDuelBloom == true,
// extrae brillos y compone Bloom aditivo sobre la escena de duelo.
void ProcessScenePostFX(
	irr::video::IVideoDriver* driver,
	bool applyDuelBloom,
	float bloomIntensity = 0.42f,
	bool applyShockwaves = false);

// Indica si existe un backdrop difuminado listo para usar en paneles Glassmorphism.
bool HasBackdropBlur();

// Dibuja un panel con Glassmorphism GPU y esquinas redondeadas SDF anti-aliased.
// Devuelve true si se renderizo con shader; false si debe usarse fallback clasico RectV/Contorno.
bool DrawGlassPanel(irr::video::IVideoDriver* driver, float x0, float y0, float x1, float y1, const GlassStyle& style);

// Dibuja el fondo animado en GPU del menu principal (arena midnight-obsidian, aurora, hexgrid y particulas).
// Cuando buildBlurredBackdrop == true, genera tambien el backdrop difuminado directo en FBO 1/4 res
// sin copiar el backbuffer MSAA (evitando stalls en pantallas Retina).
// Devuelve true si se renderizo por shader; false para usar DrawBackImage clasico.
bool DrawMenuBackground(
	irr::video::IVideoDriver* driver,
	float timeSec,
	float mouseNormX,
	float mouseNormY,
	bool buildBlurredBackdrop = true);

// ---------- Shaders GPU de efectos de duelo (Etapa 10) ----------

// Dibuja una carta disolviendose con ruido procedural y borde incandescente en GPU (1 quad, 1 pasada).
// corners[0..3] en pixeles de pantalla: 0=sup-izq, 1=sup-der, 2=inf-izq, 3=inf-der.
bool DrawCardDissolve(
	irr::video::IVideoDriver* driver,
	irr::video::ITexture* cardTex,
	const irr::core::vector2df corners[4],
	float progress,
	float hitFlash,
	float seed,
	bool invertY,
	irr::video::SColor edgeCore,
	irr::video::SColor edgeOuter);

// Dispara una onda expansiva GPU con refraccion de pantalla y aberracion cromatica.
// centerNormX/Y en [0..1] (0,0 = esquina superior-izquierda en coordenadas de pantalla Irrlicht).
void TriggerShockwave(
	float centerNormX,
	float centerNormY,
	float durationSec,
	float maxRadius,
	float strength,
	irr::video::SColor tint);

bool HasActiveShockwaves();
void ClearShockwaves();

// Dibuja el fondo animado en GPU de la arena de duelo (reactivo al turno tuyo/rival y fase de batalla).
bool DrawDuelBackground(
	irr::video::IVideoDriver* driver,
	float timeSec,
	float turnBlend,
	float battlePulse);

// Dibuja el fondo VFX GPU de Invocacion Extra Deck / Boss (Etapa 13A):
// kind: 0=Boss/Sacrificio (Oro), 1=Fusion, 2=Sincro, 3=Xyz, 4=Link, 5=Ritual.
bool DrawSummonBackdrop(
	irr::video::IVideoDriver* driver,
	int kind,
	float timeSec,
	float centerNormX,
	float centerNormY,
	float masterAlpha,
	float burstFlash,
	float dimAlpha,
	irr::video::SColor tint);

} // namespace shaders
} // namespace fino
} // namespace ygo

#endif // FINO_SHADERS_H

#ifndef FINO_SHADERS_GLSL_H
#define FINO_SHADERS_GLSL_H

// Fuentes GLSL embebidas para OpenGL 2.1 (GLSL 1.20) y OpenGL ES 2.0 (GLSL ES 1.00).
// Regla macOS OpenGL 2.1: #version 120 debe ir en el byte 0 y todos los literales float deben ser explicitos (0.0, 1.0).
// Cualquier shader puede sobreescribirse en tiempo de ejecucion colocando su archivo en ./shaders/<nombre>.

namespace ygo {
namespace fino {
namespace shaders {
namespace glsl {

// ============================================================================
// 1) SHADER DE CARTA 3D / FOIL HOLOGRAFICO EN GPU (Etapa 1)
// ============================================================================

inline constexpr const char* kCardVertGL120 = R"GLSL(#version 120

uniform mat4 uWorldMat;

varying vec2 vUV;
varying vec3 vWorldPos;
varying vec4 vClipPos;

void main() {
	vUV = gl_MultiTexCoord0.xy;
	vec4 wp = uWorldMat * gl_Vertex;
	vWorldPos = wp.xyz;
	vec4 cp = gl_ModelViewProjectionMatrix * gl_Vertex;
	vClipPos = cp;
	gl_Position = cp;
}
)GLSL";

inline constexpr const char* kCardVertGLES2 = R"GLSL(#version 100
precision highp float;

attribute vec3 inVertexPosition;
attribute vec2 inTexCoord0;

uniform mat4 uMVP;
uniform mat4 uWorldMat;

varying vec2 vUV;
varying vec3 vWorldPos;
varying vec4 vClipPos;

void main() {
	vUV = inTexCoord0;
	vec4 pos4 = vec4(inVertexPosition, 1.0);
	vec4 wp = uWorldMat * pos4;
	vWorldPos = wp.xyz;
	vec4 cp = uMVP * pos4;
	vClipPos = cp;
	gl_Position = cp;
}
)GLSL";

inline constexpr const char* kCardFragBody = R"GLSL(
uniform sampler2D uCardTex;
uniform sampler2D uFoilTex;

uniform vec3 uCamPos;
uniform vec3 uLightPos;
uniform vec3 uNormal;
uniform vec3 uTangentX;
uniform vec3 uTangentY;

// x = screenWidth, y = clipX0, z = clipX1, w = cardAspect (h / w)
uniform vec4 uScreenAndClip;
// x = alpha, y = cornerRadius, z = edgeSoftness, w = alphaCutoff
uniform vec4 uCardParams;
// x = holoIntensity, y = parallaxDepth, z = timePhase, w = glareStrength
uniform vec4 uHoloParams;
// x = fresnelStrength, y = bevelStrength, z = foilTintMix, w = hoverBoost
uniform vec4 uRimParams;

varying vec2 vUV;
varying vec3 vWorldPos;
varying vec4 vClipPos;

vec3 smoothRainbow(float t) {
	float x = abs(fract(t * 0.5) * 2.0 - 1.0);
	vec3 c = mix(vec3(0.10, 0.25, 1.00), vec3(0.00, 0.86, 1.00), smoothstep(0.00, 0.24, x));
	c = mix(c, vec3(0.24, 1.00, 0.28), smoothstep(0.24, 0.45, x));
	c = mix(c, vec3(1.00, 0.92, 0.08), smoothstep(0.45, 0.65, x));
	c = mix(c, vec3(1.00, 0.46, 0.08), smoothstep(0.65, 0.84, x));
	c = mix(c, vec3(0.96, 0.14, 0.38), smoothstep(0.84, 1.00, x));
	return c;
}

void main() {
	float aspect = uScreenAndClip.w;
	float cornerR = uCardParams.y;
	float edgeSoft = max(uCardParams.z, 0.0005);

	// 1) Esquinas suavemente redondeadas con anti-aliasing por SDF
	vec2 p = (vUV - vec2(0.5, 0.5)) * vec2(1.0, aspect);
	vec2 halfExt = vec2(0.5, 0.5 * aspect) - vec2(cornerR, cornerR);
	vec2 q = abs(p) - halfExt;
	float dist = length(max(q, vec2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - cornerR;
	float cornerMask = 1.0 - smoothstep(-edgeSoft, edgeSoft, dist);

	// 2) Recorte horizontal por pixel para listas deslizables (fino_selector)
	float clipMask = 1.0;
	if(uScreenAndClip.y > -1.0e7) {
		float invW = 1.0 / max(abs(vClipPos.w), 0.0001);
		float sx = (vClipPos.x * invW * 0.5 + 0.5) * uScreenAndClip.x;
		clipMask = clamp((sx - uScreenAndClip.y) * 0.25, 0.0, 1.0)
				 * clamp((uScreenAndClip.z - sx) * 0.25, 0.0, 1.0);
	}

	vec4 art = texture2D(uCardTex, vUV);
	float finalAlpha = art.a * uCardParams.x * cornerMask * clipMask;
	if(uCardParams.w > 0.0 && finalAlpha < uCardParams.w) {
		discard;
	}
	if(finalAlpha <= 0.001) {
		discard;
	}

	// 3) Base ortonormal e iluminacion Blinn-Phong por pixel
	vec3 N = normalize(uNormal);
	vec3 Tx = normalize(uTangentX);
	vec3 Ty = normalize(uTangentY);

	vec3 V = normalize(uCamPos - vWorldPos);
	vec3 L = normalize(uLightPos - vWorldPos);
	vec3 H = normalize(L + V);

	float ndoth = max(dot(N, H), 0.0);
	float ndotv = clamp(dot(N, V), 0.0, 1.0);

	float sheen = pow(max(ndoth, 0.0001), 10.0) * step(0.001, ndoth);
	float shine = pow(max(ndoth, 0.0001), 76.0) * step(0.001, ndoth);

	vec3 sweep = L + V;
	float sx = dot(sweep, Tx);
	float sy = dot(sweep, Ty);

	vec3 color = art.rgb;
	vec3 rainbowCol = vec3(1.0, 1.0, 1.0);

	// 4) Foil holografico por pixel con micro-paralaje al inclinar
	float holoInt = uHoloParams.x;
	if(holoInt > 0.001) {
		vec2 viewLocal = vec2(dot(V, Tx), dot(V, Ty));
		vec2 foilUV = vUV + viewLocal * uHoloParams.y;
		float foilMask = texture2D(uFoilTex, foilUV).r;
		float foilSub = texture2D(uFoilTex, vUV - viewLocal * (uHoloParams.y * 0.45)).r;

		float phase = (sx * 0.80 + sy * 0.60) * 1.90
					+ (vUV.x * 0.25 + vUV.y * aspect * 0.25)
					+ uHoloParams.z;
		rainbowCol = smoothRainbow(phase);
		vec3 rainbowSub = smoothRainbow(phase + 0.35);

		float luma = dot(art.rgb, vec3(0.299, 0.587, 0.114));
		float artLift = mix(0.78, 1.12, smoothstep(0.08, 0.75, luma));

		vec3 foilPrimary = rainbowCol * foilMask * (1.10 + 0.38 * sheen);
		vec3 foilDepth = rainbowSub * foilSub * 0.22 * (0.45 + 0.55 * sheen);
		vec3 satinIridescence = rainbowCol * (0.045 * sheen + 0.06 * shine);

		color += (foilPrimary + foilDepth + satinIridescence) * (holoInt * artLift);
	}

	// 5) Brillo especular de lamina (glare)
	float glare = (sheen * 0.075 + shine * 0.32) * uHoloParams.w;
	color += vec3(1.0, 0.99, 0.96) * glare;

	// 6) Fresnel en angulo rasante + bisel especular sutil en el borde redondeado
	float fresnel = pow(max(1.0 - ndotv, 0.0001), 3.0) * uRimParams.x;
	float bevelBand = smoothstep(-0.022, -0.002, dist) * cornerMask;
	vec2 edgeDir = normalize(p + vec2(0.0001, 0.0));
	vec2 light2D = vec2(dot(L, Tx), dot(L, Ty));
	float lightLen = length(light2D);
	float edgeCatch = (lightLen > 0.001)
		? (0.38 + 0.62 * max(dot(edgeDir, light2D / lightLen), 0.0))
		: 0.50;
	float bevel = bevelBand * edgeCatch * uRimParams.y * (1.0 + 0.45 * uRimParams.w);

	vec3 rimBase = mix(vec3(0.88, 0.93, 1.00), mix(vec3(1.0, 0.96, 0.88), rainbowCol, 0.65), uRimParams.z);
	color += rimBase * (fresnel * (0.35 + 0.65 * sheen) + bevel);

	gl_FragColor = vec4(color, finalAlpha);
}
)GLSL";

// ============================================================================
// 2) SHADERS DE POST-PROCESADO GPU: BLUR, BLOOM Y GLASSMORPHISM (Etapa 2)
// ============================================================================

inline constexpr const char* kPostQuadVertGL120 = R"GLSL(#version 120

varying vec2 vUV;
varying vec2 vScreenUV;

void main() {
	vUV = gl_MultiTexCoord0.xy;
	vScreenUV = gl_Vertex.xy * 0.5 + vec2(0.5, 0.5);
	gl_Position = vec4(gl_Vertex.xy, 0.0, 1.0);
}
)GLSL";

inline constexpr const char* kPostQuadVertGLES2 = R"GLSL(#version 100
precision highp float;

attribute vec3 inVertexPosition;
attribute vec2 inTexCoord0;

varying vec2 vUV;
varying vec2 vScreenUV;

void main() {
	vUV = inTexCoord0;
	vScreenUV = inVertexPosition.xy * 0.5 + vec2(0.5, 0.5);
	gl_Position = vec4(inVertexPosition.xy, 0.0, 1.0);
}
)GLSL";

// Extraccion de zonas luminosas con rodilla suave (soft-knee) y downsample 4-tap anti-parpadeo
inline constexpr const char* kBloomExtractFragBody = R"GLSL(
uniform sampler2D uSourceTex;
// x = texelW, y = texelH, z = threshold, w = softKnee
uniform vec4 uBloomParams;
// x = uvScaleX, y = uvScaleY, z = saturationBoost, w = unused
uniform vec4 uUVAndSat;

varying vec2 vUV;

void main() {
	vec2 uv = vUV * uUVAndSat.xy;
	vec2 d = uBloomParams.xy * 1.25;

	vec3 c0 = texture2D(uSourceTex, clamp(uv + vec2(-d.x, -d.y), vec2(0.0, 0.0), uUVAndSat.xy)).rgb;
	vec3 c1 = texture2D(uSourceTex, clamp(uv + vec2( d.x, -d.y), vec2(0.0, 0.0), uUVAndSat.xy)).rgb;
	vec3 c2 = texture2D(uSourceTex, clamp(uv + vec2(-d.x,  d.y), vec2(0.0, 0.0), uUVAndSat.xy)).rgb;
	vec3 c3 = texture2D(uSourceTex, clamp(uv + vec2( d.x,  d.y), vec2(0.0, 0.0), uUVAndSat.xy)).rgb;
	vec3 col = (c0 + c1 + c2 + c3) * 0.25;

	float threshold = uBloomParams.z;
	float knee = max(uBloomParams.w, 0.01);
	float br = max(col.r, max(col.g, col.b));
	float rq = clamp(br - threshold + knee, 0.0, 2.0 * knee);
	rq = (rq * rq) / (4.0 * knee);
	float weight = max(rq, br - threshold) / max(br, 0.0001);

	vec3 bright = col * clamp(weight, 0.0, 1.0);
	float luma = dot(bright, vec3(0.299, 0.587, 0.114));
	bright = max(mix(vec3(luma, luma, luma), bright, uUVAndSat.z), vec3(0.0, 0.0, 0.0));

	gl_FragColor = vec4(bright, 1.0);
}
)GLSL";

// Blur Gaussiano separable de 9 taps (5 muestreos lineales simetricos)
inline constexpr const char* kGaussianBlurFragBody = R"GLSL(
uniform sampler2D uSourceTex;
// x = stepX, y = stepY, z = uvMaxX, w = uvMaxY
uniform vec4 uBlurStep;

varying vec2 vUV;

void main() {
	vec2 uvMax = uBlurStep.zw;
	vec2 uv = vUV * uvMax;
	vec2 dir = uBlurStep.xy;

	vec3 sum = texture2D(uSourceTex, clamp(uv, vec2(0.0, 0.0), uvMax)).rgb * 0.227027;
	sum += texture2D(uSourceTex, clamp(uv + dir * 1.384615, vec2(0.0, 0.0), uvMax)).rgb * 0.316216;
	sum += texture2D(uSourceTex, clamp(uv - dir * 1.384615, vec2(0.0, 0.0), uvMax)).rgb * 0.316216;
	sum += texture2D(uSourceTex, clamp(uv + dir * 3.230769, vec2(0.0, 0.0), uvMax)).rgb * 0.070270;
	sum += texture2D(uSourceTex, clamp(uv - dir * 3.230769, vec2(0.0, 0.0), uvMax)).rgb * 0.070270;

	gl_FragColor = vec4(sum, 1.0);
}
)GLSL";

// Composicion aditiva del Bloom con filtro tent 4-tap para suavizar la cuadricula 1/4 res
inline constexpr const char* kBloomCompositeFragBody = R"GLSL(
uniform sampler2D uSourceTex;
// x = texelW, y = texelH, z = intensity, w = rolloff
uniform vec4 uCompParams;

varying vec2 vUV;

void main() {
	vec2 d = uCompParams.xy * 0.75;
	vec3 b = texture2D(uSourceTex, clamp(vUV + vec2(-d.x, -d.y), vec2(0.0, 0.0), vec2(1.0, 1.0))).rgb
		   + texture2D(uSourceTex, clamp(vUV + vec2( d.x, -d.y), vec2(0.0, 0.0), vec2(1.0, 1.0))).rgb
		   + texture2D(uSourceTex, clamp(vUV + vec2(-d.x,  d.y), vec2(0.0, 0.0), vec2(1.0, 1.0))).rgb
		   + texture2D(uSourceTex, clamp(vUV + vec2( d.x,  d.y), vec2(0.0, 0.0), vec2(1.0, 1.0))).rgb;
	b *= 0.25 * uCompParams.z;
	// Compresion suave de picos para evitar quemar brillos superpuestos
	b = b / (vec3(1.0, 1.0, 1.0) + b * uCompParams.w);
	gl_FragColor = vec4(b, 1.0);
}
)GLSL";

// Panel con Glassmorphism real (backdrop difuminado + vibrancy + SDF redondeado + borde especular)
inline constexpr const char* kGlassPanelFragBody = R"GLSL(
uniform sampler2D uBlurTex;
// x = widthPx, y = heightPx, z = cornerRadiusPx, w = borderWidthPx
uniform vec4 uRectSize;
uniform vec4 uTintTop;
uniform vec4 uTintBot;
uniform vec4 uBorderCol;
// x = blurMix, y = highlightStrength, z = globalAlpha, w = vibrancy
uniform vec4 uGlassParams;

varying vec2 vUV;
varying vec2 vScreenUV;

void main() {
	vec2 sizePx = max(uRectSize.xy, vec2(2.0, 2.0));
	vec2 halfSize = sizePx * 0.5;
	float r = min(uRectSize.z, min(halfSize.x, halfSize.y));

	vec2 p = (vUV - vec2(0.5, 0.5)) * sizePx;
	vec2 q = abs(p) - (halfSize - vec2(r, r));
	float dist = length(max(q, vec2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - r;

	float fillMask = 1.0 - smoothstep(-0.75, 0.75, dist);
	if(fillMask <= 0.002) {
		discard;
	}

	vec4 tint = mix(uTintTop, uTintBot, clamp(vUV.y, 0.0, 1.0));
	vec3 col = tint.rgb;

	if(uGlassParams.x > 0.001) {
		vec2 suv = clamp(vScreenUV, vec2(0.002, 0.002), vec2(0.998, 0.998));
		vec3 bg = texture2D(uBlurTex, suv).rgb;
		float luma = dot(bg, vec3(0.299, 0.587, 0.114));
		vec3 vibrantBg = max(mix(vec3(luma, luma, luma), bg, uGlassParams.w), vec3(0.0, 0.0, 0.0));
		vec3 frosted = mix(vibrantBg, tint.rgb, clamp(tint.a, 0.0, 1.0));
		col = mix(tint.rgb, frosted, clamp(uGlassParams.x, 0.0, 1.0));
	}

	// Reflejo especular sutil en la parte superior del vidrio + bisel interno superior
	float hl = uGlassParams.y;
	if(hl > 0.001) {
		float topGlow = exp(-vUV.y * 5.2) * 0.11 * hl;
		float innerRim = smoothstep(-2.4, -0.4, dist) * (1.0 - smoothstep(-0.6, 0.5, dist));
		float topRimBias = smoothstep(0.55, 0.0, vUV.y);
		col += vec3(0.86, 0.92, 1.00) * (topGlow + innerRim * topRimBias * 0.22 * hl);
	}

	// Borde redondeado anti-aliased por SDF
	float bw = uRectSize.w;
	if(bw > 0.05 && uBorderCol.a > 0.001) {
		float inner = smoothstep(-bw - 0.75, -bw + 0.75, dist);
		float borderMask = fillMask * inner;
		float topLift = mix(1.18, 0.85, clamp(vUV.y, 0.0, 1.0));
		col = mix(col, uBorderCol.rgb * topLift, clamp(uBorderCol.a * borderMask, 0.0, 1.0));
	}

	// Micro-dither 1/255 para eliminar banding en degradados oscuros
	float dither = (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
	col += vec3(dither, dither, dither);

	// Si no hay backdrop blur disponible, respetar tint.a para mantener translucidez natural
	float effectiveAlpha = (uGlassParams.x > 0.001) ? 1.0 : tint.a;
	gl_FragColor = vec4(col, fillMask * effectiveAlpha * uGlassParams.z);
}
)GLSL";

// ============================================================================
// 3) SHADER DE FONDO ANIMADO EN GPU PARA MENU PRINCIPAL (Etapa 4)
// ============================================================================

inline constexpr const char* kMenuBgFragBody = R"GLSL(
// x = timeSec, y = aspect (W/H), z = mouseX (-1..1), w = mouseY (-1..1)
uniform vec4 uBgParams;

varying vec2 vUV;

float hash21(vec2 p) {
	p = fract(p * vec2(234.34, 435.345));
	p += dot(p, p + vec2(34.23, 34.23));
	return fract(p.x * p.y);
}

// Distancia al borde de un hexagono regular (0 en centro, 0.5 en borde)
float hexDist(vec2 p) {
	p = abs(p);
	float c = dot(p, vec2(0.5, 0.8660254));
	return max(c, p.x);
}

// Coordenadas locales de hexagono + ID de celda para brillos individuales
vec4 hexCoords(vec2 uv) {
	vec2 r = vec2(1.0, 1.7320508);
	vec2 h = r * 0.5;
	vec2 a = mod(uv, r) - h;
	vec2 b = mod(uv - h, r) - h;
	vec2 gv = (dot(a, a) < dot(b, b)) ? a : b;
	vec2 id = uv - gv;
	return vec4(gv.x, gv.y, id.x, id.y);
}

float starLayer(vec2 p, float t, float scale, float speed) {
	vec2 q = p * scale;
	q.y -= t * speed;
	q.x += sin(q.y * 0.45 + t * 0.35) * 0.22;
	vec2 id = floor(q);
	vec2 gv = fract(q) - vec2(0.5, 0.5);
	float rnd = hash21(id);
	float rnd2 = hash21(id + vec2(19.3, 7.1));
	vec2 off = vec2(rnd - 0.5, rnd2 - 0.5) * 0.62;
	float d = length(gv - off);
	float size = mix(0.025, 0.085, rnd * rnd);
	float glow = smoothstep(size * 3.2, 0.0, d);
	float core = smoothstep(size, 0.0, d);
	float twinkle = 0.55 + 0.45 * sin(t * (1.2 + rnd * 2.2) + rnd2 * 6.28318);
	float visible = step(0.58, rnd);
	return (glow * 0.35 + core * 0.85) * twinkle * visible;
}

void main() {
	float t = uBgParams.x;
	float aspect = max(uBgParams.y, 0.5);
	vec2 mouse = uBgParams.zw;

	// Coordenadas centradas corregidas por aspecto
	vec2 uv = vUV;
	vec2 p = (uv - vec2(0.5, 0.5)) * vec2(aspect, 1.0);
	vec2 mp = p - mouse * vec2(0.055, -0.045);

	// 1) Cielo base midnight-obsidian con profundidad radial asimetrica
	vec3 col = mix(vec3(0.024, 0.032, 0.062), vec3(0.052, 0.074, 0.132), smoothstep(1.15, 0.05, length(mp - vec2(-0.18, 0.06))));
	col += vec3(0.015, 0.024, 0.052) * smoothstep(1.0, 0.0, length(mp - vec2(0.45, 0.25)));

	// 2) Auroras volumetricas suaves (zafiro real + oro Master Duel)
	float w1 = sin(mp.x * 2.1 + t * 0.24 + sin(mp.y * 1.8 - t * 0.18));
	float w2 = cos(mp.x * 1.5 - mp.y * 2.2 - t * 0.20);
	float dB = (mp.y - 0.14 - 0.10 * sin(mp.x * 1.4 + t * 0.16)) * 2.4;
	float auroraBlue = smoothstep(-0.35, 1.0, w1 * 0.6 + w2 * 0.4) * exp(-(dB * dB));
	float dG = (mp.y + 0.12 - 0.12 * cos(mp.x * 1.2 - t * 0.14)) * 2.6;
	float auroraGold = smoothstep(-0.25, 1.0, sin(mp.x * 1.7 - t * 0.21 + mp.y * 1.3)) * exp(-(dG * dG));
	float leftHeroGlow = exp(-length((mp - vec2(-0.46, 0.10)) * vec2(1.15, 1.35)) * 2.2);
	float rightCtaGlow = exp(-length((mp - vec2(0.36, 0.18)) * vec2(1.05, 1.45)) * 2.4);

	col += vec3(0.075, 0.185, 0.420) * auroraBlue * 0.48;
	col += vec3(0.680, 0.470, 0.150) * auroraGold * 0.22;
	col += vec3(0.760, 0.540, 0.175) * leftHeroGlow * (0.20 + 0.04 * sin(t * 0.8));
	col += vec3(0.140, 0.340, 0.620) * rightCtaGlow * 0.16;

	// 3) Reticula hexagonal sutil de arena con pulsos organicos
	vec2 hexUV = (p - mouse * vec2(0.03, -0.025)) * 5.6;
	hexUV += vec2(t * 0.04, -t * 0.025);
	vec4 hc = hexCoords(hexUV);
	float hd = hexDist(hc.xy);
	float hexEdge = smoothstep(0.455, 0.495, hd);
	float cellRnd = hash21(floor(hc.zw + vec2(0.5, 0.5)));
	float cellPulse = smoothstep(0.72, 1.0, sin(t * (0.65 + cellRnd * 0.8) + cellRnd * 18.0) * 0.5 + 0.5);
	float gridMask = smoothstep(1.15, 0.15, length(mp)) * (0.28 + 0.72 * clamp(auroraBlue + auroraGold + leftHeroGlow, 0.0, 1.0));
	vec3 hexCol = mix(vec3(0.24, 0.48, 0.82), vec3(0.92, 0.72, 0.28), clamp(auroraGold * 1.4 + leftHeroGlow * 0.9, 0.0, 1.0));
	col += hexCol * hexEdge * gridMask * 0.16;
	col += hexCol * (1.0 - hexEdge) * cellPulse * gridMask * 0.045;

	// 4) Motas de luz doradas y estelares en dos planos de paralaje
	float mFar = starLayer(p - mouse * vec2(0.035, -0.030), t, 7.0, 0.10);
	float mNear = starLayer(p - mouse * vec2(0.075, -0.065), t + 11.7, 4.4, 0.17);
	col += vec3(0.62, 0.78, 1.00) * mFar * 0.45;
	col += vec3(1.00, 0.84, 0.44) * mNear * 0.72;

	// 5) Vineta cinematografica suave + micro-dither 1/255
	float vig = smoothstep(1.38, 0.28, length(p * vec2(0.88, 1.05)));
	col *= mix(0.58, 1.0, vig);

	float dither = (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
	col = max(col + vec3(dither, dither, dither), vec3(0.0, 0.0, 0.0));

	gl_FragColor = vec4(col, 1.0);
}
)GLSL";

// ============================================================================
// 4) SHADERS GPU DE EFECTOS DE DUELO (Etapa 10):
//    - card_dissolve: disolucion energetica procedural al destruir cartas
//    - shockwave: onda expansiva con refraccion de pantalla y aberracion cromatica
//    - duel_bg: fondo animado GPU de la arena reactivo al turno y batalla
// ============================================================================

inline constexpr const char* kCardDissolveFragBody = R"GLSL(
uniform sampler2D uCardTex;
// x = progress (0..1), y = hitFlash (0..1), z = seed, w = invertY (0.0 o 1.0)
uniform vec4 uDissolveParams;
// Color del nucleo incandescente y del plasma exterior del borde
uniform vec4 uEdgeColorA;
uniform vec4 uEdgeColorB;

varying vec2 vUV;

float dHash(vec2 p) {
	p = fract(p * vec2(127.1, 311.7));
	p += dot(p, p + vec2(34.5, 34.5));
	return fract(p.x * p.y);
}

float dNoise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (vec2(3.0, 3.0) - vec2(2.0, 2.0) * f);
	float a = dHash(i);
	float b = dHash(i + vec2(1.0, 0.0));
	float c = dHash(i + vec2(0.0, 1.0));
	float d = dHash(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float dFbm(vec2 p) {
	float v = 0.0;
	v += 0.54 * dNoise(p);
	v += 0.29 * dNoise(p * 2.08 + vec2(5.2, 1.3));
	v += 0.17 * dNoise(p * 4.19 + vec2(9.1, 7.4));
	return v;
}

void main() {
	// Esquinas suavemente redondeadas SDF iguales a las cartas 3D
	float aspect = 1.4583;
	float cornerR = 0.032;
	vec2 cp = (vUV - vec2(0.5, 0.5)) * vec2(1.0, aspect);
	vec2 halfExt = vec2(0.5, 0.5 * aspect) - vec2(cornerR, cornerR);
	vec2 cq = abs(cp) - halfExt;
	float dist = length(max(cq, vec2(0.0, 0.0))) + min(max(cq.x, cq.y), 0.0) - cornerR;
	float cornerMask = 1.0 - smoothstep(-0.004, 0.004, dist);
	if(cornerMask <= 0.002) {
		discard;
	}

	float progress = clamp(uDissolveParams.x, 0.0, 1.0);
	float hitFlash = clamp(uDissolveParams.y, 0.0, 1.0);
	float seed = uDissolveParams.z;
	float invY = uDissolveParams.w;

	// Ruido organico + barrido direccional (de abajo hacia arriba en pantalla)
	float sweepY = mix(1.0 - vUV.y, vUV.y, invY);
	vec2 nUV = vUV * vec2(5.4, 7.8) + vec2(seed * 3.7, seed * 5.3 - progress * 1.4);
	float n = dFbm(nUV);
	float nDetail = dNoise(vUV * vec2(16.0, 22.0) + vec2(seed * 9.1, -progress * 4.5));
	float field = sweepY * 0.70 + n * 0.36 + nDetail * 0.08;

	// Umbral avanza de -0.10 (intacta) a 1.22 (totalmente disuelta)
	float threshold = mix(-0.10, 1.22, progress);
	float delta = field - threshold;
	if(delta < 0.0) {
		discard;
	}

	// Leve distorsion termica en las UV justo pegado al borde ardiente
	float rimHeat = exp(-delta * 16.0) * smoothstep(0.0, 0.12, progress);
	vec2 heatOff = vec2(
		sin(vUV.y * 34.0 + progress * 24.0 + seed * 6.0),
		cos(vUV.x * 28.0 - progress * 19.0 + seed * 4.0)
	) * (0.008 * rimHeat);
	vec4 art = texture2D(uCardTex, clamp(vUV + heatOff, vec2(0.001, 0.001), vec2(0.999, 0.999)));

	// Zona 1: papel carbonizado cerca del frente
	float charBand = (1.0 - smoothstep(0.06, 0.24, delta)) * smoothstep(0.0, 0.10, progress);
	vec3 col = mix(art.rgb, art.rgb * vec3(0.22, 0.14, 0.10), charBand * 0.85);

	// Zona 2: halo de llama/plasma exterior
	float outerEdge = (1.0 - smoothstep(0.02, 0.13, delta)) * smoothstep(0.0, 0.08, progress);
	col = mix(col, uEdgeColorB.rgb * 1.35, outerEdge * 0.92);

	// Zona 3: nucleo incandescente en el filo exacto (supera umbral Bloom para resplandor real)
	float innerCore = (1.0 - smoothstep(0.0, 0.048, delta)) * smoothstep(0.0, 0.06, progress);
	float crackle = 0.78 + 0.42 * nDetail;
	col += uEdgeColorA.rgb * (innerCore * 1.65 * crackle);

	// Destello inicial de impacto al comenzar la destruccion
	col = mix(col, mix(vec3(1.0, 0.98, 0.92), uEdgeColorA.rgb, 0.35), hitFlash * 0.62);

	// Suavizado anti-aliased en el borde exacto de disolucion
	float edgeAlpha = smoothstep(0.0, 0.014, delta);
	float alpha = art.a * cornerMask * edgeAlpha;
	gl_FragColor = vec4(col, alpha);
}
)GLSL";

inline constexpr const char* kShockwaveFragBody = R"GLSL(
uniform sampler2D uSourceTex;
// x = centerU (0..1), y = centerV (0..1), z = radius, w = aspect (W/H)
uniform vec4 uWaveGeom;
// x = ringWidth, y = refractStrength, z = fadeAlpha (0..1), w = chromaSplit
uniform vec4 uWaveParams;
// x = uvMaxX, y = uvMaxY, z = unused, w = unused
uniform vec4 uUVMax;
// rgb = color de la cresta energetica, a = intensidad del halo
uniform vec4 uWaveTint;

varying vec2 vUV;

void main() {
	float aspect = max(uWaveGeom.w, 0.5);
	vec2 d = (vUV - uWaveGeom.xy) * vec2(aspect, 1.0);
	float dist = length(d);
	float diff = dist - uWaveGeom.z;
	float w = max(uWaveParams.x, 0.01);

	float band = smoothstep(w, 0.0, abs(diff));
	if(band <= 0.002) {
		discard;
	}

	float band2 = band * band;
	float fade = clamp(uWaveParams.z, 0.0, 1.0);
	vec2 dir = d / max(dist, 0.0001);
	vec2 dirUV = vec2(dir.x / aspect, dir.y);

	// Desplazamiento tipo lente en forma de onda S + sutil aberracion cromatica RGB
	float waveShape = sin(clamp(diff / w, -1.0, 1.0) * 3.14159265);
	float disp = waveShape * uWaveParams.y * fade * band;
	float chroma = uWaveParams.w * fade * band2;

	vec2 uvMin = vec2(0.001, 0.001);
	vec2 uvLim = max(uUVMax.xy - vec2(0.001, 0.001), uvMin);
	vec2 baseUV = vUV * uUVMax.xy;
	vec2 stepUV = dirUV * uUVMax.xy;

	vec2 uvR = clamp(baseUV - stepUV * (disp + chroma), uvMin, uvLim);
	vec2 uvG = clamp(baseUV - stepUV * disp, uvMin, uvLim);
	vec2 uvB = clamp(baseUV - stepUV * (disp - chroma), uvMin, uvLim);

	vec3 col;
	col.r = texture2D(uSourceTex, uvR).r;
	col.g = texture2D(uSourceTex, uvG).g;
	col.b = texture2D(uSourceTex, uvB).b;

	// Cresta luminosa fina en el centro del anillo + eco interior sutil
	float crestArg = diff / max(w * 0.26, 0.004);
	float crest = exp(-(crestArg * crestArg)) * fade * uWaveTint.a;
	float innerArg = (diff + w * 0.36) / max(w * 0.22, 0.004);
	float innerEcho = exp(-(innerArg * innerArg)) * fade * uWaveTint.a * 0.38;

	col += uWaveTint.rgb * (crest + innerEcho);
	col += vec3(1.0, 0.98, 0.92) * (crest * 0.35);

	float alpha = clamp(band * 1.20 * fade, 0.0, 1.0);
	gl_FragColor = vec4(col, alpha);
}
)GLSL";

inline constexpr const char* kDuelBgFragBody = R"GLSL(
// x = timeSec, y = aspect (W/H), z = turnBlend (0 = tu turno, 1 = turno rival), w = battlePulse (0..1)
uniform vec4 uDuelBgParams;

varying vec2 vUV;

float dbgHash(vec2 p) {
	p = fract(p * vec2(234.34, 435.345));
	p += dot(p, p + vec2(34.23, 34.23));
	return fract(p.x * p.y);
}

float dbgMotes(vec2 p, float t, float scale, float speed) {
	vec2 q = p * scale;
	q.y -= t * speed;
	q.x += sin(q.y * 0.55 + t * 0.28) * 0.18;
	vec2 id = floor(q);
	vec2 gv = fract(q) - vec2(0.5, 0.5);
	float r1 = dbgHash(id);
	float r2 = dbgHash(id + vec2(17.1, 9.3));
	vec2 off = vec2(r1 - 0.5, r2 - 0.5) * 0.62;
	float d = length(gv - off);
	float sz = mix(0.022, 0.072, r1 * r1);
	float glow = smoothstep(sz * 3.0, 0.0, d);
	float core = smoothstep(sz, 0.0, d);
	float tw = 0.55 + 0.45 * sin(t * (1.1 + r1 * 1.9) + r2 * 6.28318);
	return (glow * 0.35 + core * 0.80) * tw * step(0.64, r1);
}

void main() {
	float t = uDuelBgParams.x;
	float aspect = max(uDuelBgParams.y, 0.5);
	float turnB = clamp(uDuelBgParams.z, 0.0, 1.0);
	float battle = clamp(uDuelBgParams.w, 0.0, 1.0);

	vec2 uv = vUV;
	vec2 p = (uv - vec2(0.5, 0.5)) * vec2(aspect, 1.0);

	// 1) Paleta base midnight-obsidian profunda (alto contraste para el tablero 3D)
	vec3 colBot = vec3(0.016, 0.022, 0.044);
	vec3 colMid = mix(vec3(0.032, 0.048, 0.095), vec3(0.046, 0.028, 0.072), turnB);
	vec3 colTop = mix(vec3(0.024, 0.042, 0.088), vec3(0.056, 0.022, 0.052), turnB);
	vec3 col = mix(colBot, colMid, smoothstep(0.0, 0.58, uv.y));
	col = mix(col, colTop, smoothstep(0.58, 1.0, uv.y));

	// 2) Colores de acento segun el turno activo (+ pulso calido en Battle Phase)
	vec3 accentMain = mix(vec3(0.16, 0.44, 0.92), vec3(0.76, 0.18, 0.34), turnB);
	vec3 accentGold = mix(vec3(0.92, 0.70, 0.24), vec3(0.56, 0.28, 0.88), turnB);
	accentMain = mix(accentMain, vec3(0.96, 0.34, 0.14), battle * 0.45);
	accentGold = mix(accentGold, vec3(1.00, 0.68, 0.20), battle * 0.55);

	// 3) Corrientes volumetricas suaves en periferia y horizonte superior
	float w1 = sin(p.x * 2.2 + t * 0.20 + sin(p.y * 2.1 - t * 0.15));
	float w2 = cos(p.x * 1.6 - p.y * 2.4 - t * 0.17);
	float nebula = smoothstep(-0.30, 1.0, w1 * 0.55 + w2 * 0.45);

	float horD = (uv.y - 0.82 - 0.045 * sin(p.x * 1.8 + t * 0.18)) * 4.4;
	float horizonGlow = exp(-(horD * horD));
	float sideMask = smoothstep(0.28, 1.05, abs(p.x));
	float boardClear = smoothstep(0.20, 0.72, length((uv - vec2(0.50, 0.44)) * vec2(1.15, 1.45)));

	col += accentMain * (horizonGlow * 0.26 + nebula * sideMask * 0.15);
	col += accentGold * (horizonGlow * nebula * 0.14 + nebula * boardClear * 0.06);

	// 4) Reticula de arena en perspectiva sutil (enmarca el tablero sin ensuciar las cartas)
	float persp = 1.0 / (0.34 + (1.0 - uv.y) * 1.20);
	vec2 gUV = vec2((uv.x - 0.5) * aspect * persp * 2.4, persp * 1.65 - t * 0.14);
	vec2 gf = abs(fract(gUV) - vec2(0.5, 0.5));
	float gx = smoothstep(0.472, 0.496, gf.x);
	float gy = smoothstep(0.472, 0.496, gf.y);
	float grid = max(gx, gy);
	float gridFade = smoothstep(0.96, 0.52, uv.y) * smoothstep(0.02, 0.35, uv.y) * (0.30 + 0.70 * boardClear);
	float pulseWave = 0.72 + 0.28 * sin(persp * 2.2 - t * (1.2 + battle * 1.4));
	col += mix(accentMain, accentGold, 0.35) * (grid * gridFade * pulseWave * 0.13);

	// 5) Motas luminosas flotantes en los margenes (nunca distraen del centro del campo)
	float m1 = dbgMotes(p, t, 6.4, 0.085);
	float m2 = dbgMotes(p + vec2(0.31, 0.17), t + 7.3, 4.2, 0.135);
	float moteMask = 0.25 + 0.75 * boardClear;
	col += mix(vec3(0.65, 0.82, 1.00), accentGold, 0.45) * (m1 * 0.26 * moteMask);
	col += accentGold * (m2 * 0.40 * moteMask);

	// 6) Vineta suave + micro-dither 1/255
	float vig = smoothstep(1.42, 0.30, length(p * vec2(0.86, 1.04)));
	col *= mix(0.56, 1.0, vig);

	float dither = (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
	col = max(col + vec3(dither, dither, dither), vec3(0.0, 0.0, 0.0));

	gl_FragColor = vec4(col, 1.0);
}
)GLSL";

// ============================================================================
// 5) SHADER GPU DE INVOCACIONES EXTRA DECK / BOSS (Etapa 13A):
//    - summon_vfx: fondos procedurales por mecanica en 1 pasada GPU
//      0 = Boss/Sacrificio (Oro imperial), 1 = Fusion (Vortice violeta),
//      2 = Sincro (Anillos esmeralda + haz estelar), 3 = Xyz (Galaxia + aros overlay),
//      4 = Link (Circuito hexagonal cian), 5 = Ritual (Sello runico zafiro)
// ============================================================================

inline constexpr const char* kSummonVfxFragBody = R"GLSL(
// x = timeSec, y = aspect, z = kind (0..5), w = masterAlpha
uniform vec4 uSummonParams;
// x = centerU (0..1), y = centerV (0..1, GL abajo=0), z = burstFlash (0..1), w = dimAlpha (0..1)
uniform vec4 uSummonCenter;
// rgb = tinte principal de la mecanica, a = intensidad de energia
uniform vec4 uSummonColor;

varying vec2 vUV;

float svHash(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + vec2(45.32, 45.32));
	return fract(p.x * p.y);
}

vec2 svRot(vec2 p, float a) {
	float c = cos(a);
	float s = sin(a);
	return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

float svHexDist(vec2 p) {
	p = abs(p);
	return max(dot(p, normalize(vec2(1.0, 1.7320508))), p.x);
}

vec4 svHexCoords(vec2 uv) {
	vec2 r = vec2(1.0, 1.7320508);
	vec2 h = r * 0.5;
	vec2 a = mod(uv, r) - h;
	vec2 b = mod(uv - h, r) - h;
	vec2 gv = dot(a, a) < dot(b, b) ? a : b;
	return vec4(gv.x, gv.y, uv.x - gv.x, uv.y - gv.y);
}

float svStars(vec2 p, float t, float scale) {
	vec2 q = p * scale;
	vec2 id = floor(q);
	vec2 gv = fract(q) - vec2(0.5, 0.5);
	float r1 = svHash(id);
	float r2 = svHash(id + vec2(19.7, 7.3));
	vec2 off = vec2(r1 - 0.5, r2 - 0.5) * 0.65;
	float d = length(gv - off);
	float sz = mix(0.025, 0.085, r1 * r1);
	float tw = 0.50 + 0.50 * sin(t * (2.2 + r1 * 3.5) + r2 * 6.28318);
	return (smoothstep(sz * 3.0, 0.0, d) * 0.45 + smoothstep(sz, 0.0, d)) * tw * step(0.58, r1);
}

float svPolygonRing(vec2 p, float sides, float radius, float thickness) {
	float a = atan(p.y, p.x);
	float seg = 6.2831853 / sides;
	float d = cos(floor(0.5 + a / seg) * seg - a) * length(p);
	return exp(-abs(d - radius) / max(thickness, 0.002));
}

void main() {
	float t = uSummonParams.x;
	float aspect = max(uSummonParams.y, 0.5);
	float kind = uSummonParams.z;
	float masterA = clamp(uSummonParams.w, 0.0, 1.0);
	float burst = clamp(uSummonCenter.z, 0.0, 1.0);
	float dimA = clamp(uSummonCenter.w, 0.0, 1.0);

	vec2 p = (vUV - uSummonCenter.xy) * vec2(aspect, 1.0);
	float r = length(p);
	float ang = atan(p.y, p.x);

	vec3 tint = uSummonColor.rgb;
	vec3 fx = vec3(0.0, 0.0, 0.0);

	if(kind > 0.5 && kind < 1.5) {
		// 1) FUSION: doble vortice espiral purpura/magenta y cian convergiendo al centro
		float logR = log(r + 0.045);
		float s1 = sin(ang * 3.0 - logR * 10.5 + t * 5.8);
		float s2 = sin(ang * 5.0 - logR * 7.2 + t * 3.9 + 1.4);
		float s3 = cos(ang * 2.0 + logR * 6.0 - t * 4.4);
		float armA = smoothstep(0.15, 0.98, s1) * exp(-r * 1.35);
		float armB = smoothstep(0.25, 0.98, s2) * exp(-r * 1.65);
		float rim = exp(-abs(r - (0.38 + 0.025 * sin(t * 5.0 + ang * 3.0))) * 18.0);
		float core = exp(-r * 4.2);
		vec3 colViolet = vec3(0.76, 0.24, 1.00);
		vec3 colCyan = vec3(0.24, 0.84, 1.00);
		vec3 colMag = vec3(1.00, 0.34, 0.82);
		fx += colViolet * armA * 0.92;
		fx += mix(colCyan, colMag, s3 * 0.5 + 0.5) * armB * 0.72;
		fx += mix(colViolet, vec3(1.0, 0.90, 1.0), 0.45) * rim * 0.65;
		fx += vec3(1.0, 0.88, 1.0) * core * 0.70;
	} else if(kind >= 1.5 && kind < 2.5) {
		// 2) SINCRO: anillos esmeralda inclinados en 3D + pilar ascendente estelar
		vec3 colEme = vec3(0.24, 0.96, 0.62);
		vec3 colMint = vec3(0.72, 1.00, 0.90);
		float beam = exp(-abs(p.x) * 7.8) * (0.65 + 0.35 * sin(p.y * 14.0 - t * 14.0));
		float beamWide = exp(-abs(p.x) * 2.6) * 0.28;
		fx += mix(colEme, colMint, 0.55) * (beam * 0.62 + beamWide);
		for(int i = 0; i < 3; ++i) {
			float fi = float(i);
			float rotA = 0.24 - fi * 0.14 + sin(t * 1.6 + fi * 2.1) * 0.06;
			vec2 rp = svRot(p - vec2(0.0, (fi - 1.0) * 0.10), rotA);
			vec2 ep = vec2(rp.x, rp.y * 3.1);
			float rad = 0.34 + fi * 0.11 + 0.015 * sin(t * 4.5 + fi);
			float dRing = abs(length(ep) - rad);
			float ring = exp(-dRing * 52.0);
			float ringHalo = exp(-dRing * 12.0) * 0.32;
			fx += mix(colEme, vec3(1.0, 1.0, 1.0), ring * 0.65) * (ring * 0.95 + ringHalo);
		}
		float starCross = exp(-abs(p.x) * 28.0) * exp(-abs(p.y) * 2.8) + exp(-abs(p.y) * 28.0) * exp(-abs(p.x) * 2.8);
		fx += vec3(0.92, 1.00, 0.96) * starCross * 0.55;
		fx += colMint * svStars(p - vec2(0.0, t * 0.35), t, 7.5) * 0.85;
	} else if(kind >= 2.5 && kind < 3.5) {
		// 3) XYZ: galaxia cosmica profunda + anillos dorados Overlay orbitando en 3D
		vec3 colVoid = vec3(0.28, 0.16, 0.72);
		vec3 colGold = vec3(1.00, 0.80, 0.26);
		float swirl = sin(ang * 2.0 + r * 11.0 - t * 4.2);
		float swirl2 = cos(ang * 4.0 + r * 7.5 - t * 2.9);
		float nebula = (smoothstep(-0.2, 1.0, swirl) * 0.65 + smoothstep(0.0, 1.0, swirl2) * 0.35) * exp(-r * 1.45);
		float bhEdge = exp(-abs(r - 0.24) * 16.0);
		fx += colVoid * nebula * 0.85;
		fx += mix(vec3(0.50, 0.36, 1.00), colGold, 0.45) * bhEdge * 0.55;
		vec2 o1 = svRot(p, 0.52 + t * 0.35);
		float dO1 = abs(length(vec2(o1.x, o1.y * 2.7)) - 0.46);
		vec2 o2 = svRot(p, -0.58 - t * 0.28);
		float dO2 = abs(length(vec2(o2.x, o2.y * 2.5)) - 0.40);
		float orb = exp(-dO1 * 42.0) + exp(-dO2 * 42.0);
		float orbGlow = (exp(-dO1 * 11.0) + exp(-dO2 * 11.0)) * 0.30;
		fx += mix(colGold, vec3(1.0, 0.96, 0.82), clamp(orb, 0.0, 1.0) * 0.55) * (orb * 0.92 + orbGlow);
		fx += mix(vec3(0.76, 0.84, 1.0), colGold, 0.4) * svStars(svRot(p, t * 0.08), t, 8.5) * 0.95;
	} else if(kind >= 3.5 && kind < 4.5) {
		// 4) LINK: circuito hexagonal electrico cian + 8 canales radiales de flechas Link
		vec3 colCyan = vec3(0.14, 0.74, 1.00);
		vec3 colBlue = vec3(0.22, 0.42, 1.00);
		vec4 hc = svHexCoords(p * 6.5 + vec2(0.0, -t * 0.22));
		float hd = svHexDist(hc.xy);
		float hexLine = smoothstep(0.44, 0.492, hd);
		float wave = smoothstep(0.18, 0.0, abs(r - fract(t * 0.72) * 1.15));
		float hexMask = exp(-r * 1.25) * (0.45 + 1.15 * wave);
		fx += mix(colBlue, colCyan, 0.65) * hexLine * hexMask * 0.72;
		// 8 ejes de flechas Link + anillo de circuito
		float lc = abs(cos(ang * 4.0));
		float lc2 = lc * lc;
		float lc4 = lc2 * lc2;
		float lc8 = lc4 * lc4;
		float lane = lc8 * lc8 * lc2;
		float pulse = 0.5 + 0.5 * sin(r * 18.0 - t * 11.0);
		float circRing = exp(-abs(r - 0.42) * 34.0) + exp(-abs(r - 0.34) * 28.0) * 0.55;
		fx += mix(colCyan, vec3(0.86, 0.98, 1.0), 0.35) * (lane * exp(-r * 1.5) * (0.45 + 0.55 * pulse) * 0.75 + circRing * 0.80);
		fx += vec3(0.75, 0.95, 1.0) * exp(-r * 4.0) * 0.52;
	} else if(kind >= 4.5) {
		// 5) RITUAL: sello magico runico doble rotando en azul zafiro + llamas misticas
		vec3 colSapph = vec3(0.24, 0.58, 1.00);
		vec3 colIce = vec3(0.68, 0.88, 1.00);
		float cOuter = exp(-abs(r - 0.46) * 38.0) + exp(-abs(r - 0.39) * 32.0) * 0.75;
		float cInner = exp(-abs(r - 0.27) * 30.0) * 0.65;
		float tri1 = svPolygonRing(svRot(p, t * 0.75), 3.0, 0.24, 0.014);
		float tri2 = svPolygonRing(svRot(p, -t * 0.75 + 1.04719), 3.0, 0.24, 0.014);
		float runes = smoothstep(0.35, 0.85, sin(ang * 18.0 + t * 2.4)) * exp(-abs(r - 0.425) * 44.0);
		float flame = exp(-abs(p.x) * 4.2) * (0.45 + 0.55 * sin(p.x * 16.0 + p.y * 8.0 - t * 9.0)) * smoothstep(-0.65, 0.45, p.y);
		fx += mix(colSapph, colIce, 0.45) * (cOuter * 0.85 + cInner * 0.60 + (tri1 + tri2) * 0.65 + runes * 0.75);
		fx += colSapph * max(0.0, flame) * 0.32;
		fx += colIce * exp(-r * 3.8) * 0.55;
	} else {
		// 0) BOSS / SACRIFICIO / NIVEL 7+: rayos imperiales dorados + halo solar
		vec3 colGold = vec3(1.00, 0.76, 0.24);
		vec3 colWarm = vec3(1.00, 0.94, 0.72);
		float r1c = abs(cos(ang * 6.0 + t * 0.65));
		float r1c2 = r1c * r1c;
		float rays1 = r1c2 * r1c2 * r1c2;
		float r2c = abs(cos(ang * 9.0 - t * 0.42 + 0.4));
		float r2c2 = r2c * r2c;
		float r2c4 = r2c2 * r2c2;
		float rays2 = r2c4 * r2c4 * r2c2;
		float halo = exp(-abs(r - 0.38) * 20.0) + exp(-abs(r - 0.48) * 14.0) * 0.45;
		fx += colGold * (rays1 * 0.52 + rays2 * 0.38) * exp(-r * 1.15);
		fx += mix(colGold, colWarm, 0.50) * halo * 0.68;
		fx += colWarm * exp(-r * 3.6) * 0.60;
		fx += colWarm * svStars(p - vec2(0.0, t * 0.24), t, 7.0) * 0.65;
	}

	// Destello inicial al revelarse la carta Boss
	float flashCore = exp(-r * 2.6) * burst;
	fx += mix(tint, vec3(1.0, 0.98, 0.94), 0.68) * flashCore * 1.25;

	// Fondo atmosferico oscuro con vineta teñida de la mecanica
	float vig = smoothstep(0.18, 1.18, r);
	vec3 bgTint = mix(vec3(0.015, 0.020, 0.042), tint * 0.14, 0.42);
	float bgAlpha = dimA * mix(0.56, 0.88, vig);
	float fxEnergy = clamp(max(fx.r, max(fx.g, fx.b)), 0.0, 1.0);
	float outAlpha = clamp(max(bgAlpha, fxEnergy * 0.92), 0.0, 0.96) * masterA;

	vec3 finalRGB = bgTint * bgAlpha + fx * (0.95 * uSummonColor.a);
	finalRGB = finalRGB / max(outAlpha / max(masterA, 0.001), 0.18);
	finalRGB = clamp(finalRGB, vec3(0.0, 0.0, 0.0), vec3(1.35, 1.35, 1.35));

	gl_FragColor = vec4(finalRGB, outAlpha);
}
)GLSL";

} // namespace glsl
} // namespace shaders
} // namespace fino
} // namespace ygo

#endif // FINO_SHADERS_GLSL_H

#include "fino_shaders.h"
#include "fino_shaders_glsl.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "fmt.h"
#include "logging.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <GL/gl.h>
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_ACTIVE_TEXTURE
#define GL_ACTIVE_TEXTURE 0x84E0
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME 0x8CD1
#endif
#elif defined(__linux__)
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#endif
#include <GL/gl.h>
#include <GL/glext.h>
#endif

namespace ygo {
namespace fino {
namespace shaders {
namespace {

// Carga un shader desde ./shaders/<nombre> si existe en disco; de lo contrario usa el embebido.
std::string LoadShaderSource(const char* filename, const char* embedded, bool& outFromDisk) {
	outFromDisk = false;
	if(filename && filename[0]) {
		std::string path = std::string("./shaders/") + filename;
		std::ifstream f(path.c_str(), std::ios::in | std::ios::binary);
		if(f.good()) {
			std::ostringstream ss;
			ss << f.rdbuf();
			std::string content = ss.str();
			if(!content.empty()) {
				outFromDisk = true;
				return content;
			}
		}
	}
	return embedded ? std::string(embedded) : std::string();
}

// ============================================================================
// CALLBACKS DE UNIFORMS
// ============================================================================

class CardShaderCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	CardParams current{};
	bool isGLES2 = false;

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idWorldMat = services->getVertexShaderConstantID("uWorldMat");
			idMVP = services->getVertexShaderConstantID("uMVP");
			idCardTex = services->getPixelShaderConstantID("uCardTex");
			idFoilTex = services->getPixelShaderConstantID("uFoilTex");
			idCamPos = services->getPixelShaderConstantID("uCamPos");
			idLightPos = services->getPixelShaderConstantID("uLightPos");
			idNormal = services->getPixelShaderConstantID("uNormal");
			idTangentX = services->getPixelShaderConstantID("uTangentX");
			idTangentY = services->getPixelShaderConstantID("uTangentY");
			idScreenAndClip = services->getPixelShaderConstantID("uScreenAndClip");
			idCardParams = services->getPixelShaderConstantID("uCardParams");
			idHoloParams = services->getPixelShaderConstantID("uHoloParams");
			idRimParams = services->getPixelShaderConstantID("uRimParams");
			idsResolved = true;
		}

		if(idWorldMat >= 0)
			services->setVertexShaderConstant(idWorldMat, current.worldMat.pointer(), 16);

		if(isGLES2 && idMVP >= 0) {
			auto* drv = services->getVideoDriver();
			irr::core::matrix4 mvp = drv->getTransform(irr::video::ETS_PROJECTION);
			mvp *= drv->getTransform(irr::video::ETS_VIEW);
			mvp *= drv->getTransform(irr::video::ETS_WORLD);
			services->setVertexShaderConstant(idMVP, mvp.pointer(), 16);
		}

		const irr::s32 tex0 = 0;
		const irr::s32 tex1 = 1;
		if(idCardTex >= 0)
			services->setPixelShaderConstant(idCardTex, &tex0, 1);
		if(idFoilTex >= 0)
			services->setPixelShaderConstant(idFoilTex, &tex1, 1);

		const float cam[3] = { current.camPos.X, current.camPos.Y, current.camPos.Z };
		const float light[3] = { current.lightPos.X, current.lightPos.Y, current.lightPos.Z };
		const float norm[3] = { current.normal.X, current.normal.Y, current.normal.Z };
		const float tx[3] = { current.tangentX.X, current.tangentX.Y, current.tangentX.Z };
		const float ty[3] = { current.tangentY.X, current.tangentY.Y, current.tangentY.Z };

		if(idCamPos >= 0)
			services->setPixelShaderConstant(idCamPos, cam, 3);
		if(idLightPos >= 0)
			services->setPixelShaderConstant(idLightPos, light, 3);
		if(idNormal >= 0)
			services->setPixelShaderConstant(idNormal, norm, 3);
		if(idTangentX >= 0)
			services->setPixelShaderConstant(idTangentX, tx, 3);
		if(idTangentY >= 0)
			services->setPixelShaderConstant(idTangentY, ty, 3);

		const float screenAndClip[4] = { current.screenWidth, current.clipX0, current.clipX1, current.aspect };
		const float cardParams[4] = { current.alpha, current.cornerRadius, current.edgeSoftness, current.alphaCutoff };
		const float holoParams[4] = { current.holoIntensity, current.parallaxDepth, current.timePhase, current.glareStrength };
		const float rimParams[4] = { current.fresnelStrength, current.bevelStrength, current.foilTintMix, current.hoverBoost };

		if(idScreenAndClip >= 0)
			services->setPixelShaderConstant(idScreenAndClip, screenAndClip, 4);
		if(idCardParams >= 0)
			services->setPixelShaderConstant(idCardParams, cardParams, 4);
		if(idHoloParams >= 0)
			services->setPixelShaderConstant(idHoloParams, holoParams, 4);
		if(idRimParams >= 0)
			services->setPixelShaderConstant(idRimParams, rimParams, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idWorldMat = -1;
	irr::s32 idMVP = -1;
	irr::s32 idCardTex = -1;
	irr::s32 idFoilTex = -1;
	irr::s32 idCamPos = -1;
	irr::s32 idLightPos = -1;
	irr::s32 idNormal = -1;
	irr::s32 idTangentX = -1;
	irr::s32 idTangentY = -1;
	irr::s32 idScreenAndClip = -1;
	irr::s32 idCardParams = -1;
	irr::s32 idHoloParams = -1;
	irr::s32 idRimParams = -1;
};

class BloomExtractCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float bloomParams[4] = { 0.001f, 0.001f, 0.68f, 0.28f };
	float uvAndSat[4] = { 1.f, 1.f, 1.18f, 0.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idSource = services->getPixelShaderConstantID("uSourceTex");
			idBloomParams = services->getPixelShaderConstantID("uBloomParams");
			idUVAndSat = services->getPixelShaderConstantID("uUVAndSat");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idSource >= 0) services->setPixelShaderConstant(idSource, &tex0, 1);
		if(idBloomParams >= 0) services->setPixelShaderConstant(idBloomParams, bloomParams, 4);
		if(idUVAndSat >= 0) services->setPixelShaderConstant(idUVAndSat, uvAndSat, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idSource = -1;
	irr::s32 idBloomParams = -1;
	irr::s32 idUVAndSat = -1;
};

class GaussianBlurCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float blurStep[4] = { 0.002f, 0.f, 1.f, 1.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idSource = services->getPixelShaderConstantID("uSourceTex");
			idBlurStep = services->getPixelShaderConstantID("uBlurStep");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idSource >= 0) services->setPixelShaderConstant(idSource, &tex0, 1);
		if(idBlurStep >= 0) services->setPixelShaderConstant(idBlurStep, blurStep, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idSource = -1;
	irr::s32 idBlurStep = -1;
};

class BloomCompositeCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float compParams[4] = { 0.002f, 0.002f, 0.42f, 0.35f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idSource = services->getPixelShaderConstantID("uSourceTex");
			idCompParams = services->getPixelShaderConstantID("uCompParams");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idSource >= 0) services->setPixelShaderConstant(idSource, &tex0, 1);
		if(idCompParams >= 0) services->setPixelShaderConstant(idCompParams, compParams, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idSource = -1;
	irr::s32 idCompParams = -1;
};

class GlassPanelCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float rectSize[4] = { 100.f, 100.f, 10.f, 1.25f };
	float tintTop[4] = { 0.06f, 0.08f, 0.13f, 0.70f };
	float tintBot[4] = { 0.04f, 0.05f, 0.08f, 0.80f };
	float borderCol[4] = { 0.83f, 0.68f, 0.32f, 0.55f };
	float glassParams[4] = { 1.f, 0.85f, 1.f, 1.18f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idBlurTex = services->getPixelShaderConstantID("uBlurTex");
			idRectSize = services->getPixelShaderConstantID("uRectSize");
			idTintTop = services->getPixelShaderConstantID("uTintTop");
			idTintBot = services->getPixelShaderConstantID("uTintBot");
			idBorderCol = services->getPixelShaderConstantID("uBorderCol");
			idGlassParams = services->getPixelShaderConstantID("uGlassParams");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idBlurTex >= 0) services->setPixelShaderConstant(idBlurTex, &tex0, 1);
		if(idRectSize >= 0) services->setPixelShaderConstant(idRectSize, rectSize, 4);
		if(idTintTop >= 0) services->setPixelShaderConstant(idTintTop, tintTop, 4);
		if(idTintBot >= 0) services->setPixelShaderConstant(idTintBot, tintBot, 4);
		if(idBorderCol >= 0) services->setPixelShaderConstant(idBorderCol, borderCol, 4);
		if(idGlassParams >= 0) services->setPixelShaderConstant(idGlassParams, glassParams, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idBlurTex = -1;
	irr::s32 idRectSize = -1;
	irr::s32 idTintTop = -1;
	irr::s32 idTintBot = -1;
	irr::s32 idBorderCol = -1;
	irr::s32 idGlassParams = -1;
};

class MenuBgCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float bgParams[4] = { 0.f, 1.6f, 0.f, 0.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idBgParams = services->getPixelShaderConstantID("uBgParams");
			idsResolved = true;
		}
		if(idBgParams >= 0)
			services->setPixelShaderConstant(idBgParams, bgParams, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idBgParams = -1;
};

class CardDissolveCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float dissolveParams[4] = { 0.f, 0.f, 0.f, 0.f };
	float edgeColorA[4] = { 1.f, 0.92f, 0.55f, 1.f };
	float edgeColorB[4] = { 1.f, 0.34f, 0.06f, 1.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idCardTex = services->getPixelShaderConstantID("uCardTex");
			idDissolveParams = services->getPixelShaderConstantID("uDissolveParams");
			idEdgeColorA = services->getPixelShaderConstantID("uEdgeColorA");
			idEdgeColorB = services->getPixelShaderConstantID("uEdgeColorB");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idCardTex >= 0) services->setPixelShaderConstant(idCardTex, &tex0, 1);
		if(idDissolveParams >= 0) services->setPixelShaderConstant(idDissolveParams, dissolveParams, 4);
		if(idEdgeColorA >= 0) services->setPixelShaderConstant(idEdgeColorA, edgeColorA, 4);
		if(idEdgeColorB >= 0) services->setPixelShaderConstant(idEdgeColorB, edgeColorB, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idCardTex = -1;
	irr::s32 idDissolveParams = -1;
	irr::s32 idEdgeColorA = -1;
	irr::s32 idEdgeColorB = -1;
};

class ShockwaveCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float waveGeom[4] = { 0.5f, 0.5f, 0.2f, 1.6f };
	float waveParams[4] = { 0.10f, 0.035f, 1.f, 0.012f };
	float uvMax[4] = { 1.f, 1.f, 0.f, 0.f };
	float waveTint[4] = { 1.f, 0.82f, 0.38f, 0.55f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idSourceTex = services->getPixelShaderConstantID("uSourceTex");
			idWaveGeom = services->getPixelShaderConstantID("uWaveGeom");
			idWaveParams = services->getPixelShaderConstantID("uWaveParams");
			idUVMax = services->getPixelShaderConstantID("uUVMax");
			idWaveTint = services->getPixelShaderConstantID("uWaveTint");
			idsResolved = true;
		}
		const irr::s32 tex0 = 0;
		if(idSourceTex >= 0) services->setPixelShaderConstant(idSourceTex, &tex0, 1);
		if(idWaveGeom >= 0) services->setPixelShaderConstant(idWaveGeom, waveGeom, 4);
		if(idWaveParams >= 0) services->setPixelShaderConstant(idWaveParams, waveParams, 4);
		if(idUVMax >= 0) services->setPixelShaderConstant(idUVMax, uvMax, 4);
		if(idWaveTint >= 0) services->setPixelShaderConstant(idWaveTint, waveTint, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idSourceTex = -1;
	irr::s32 idWaveGeom = -1;
	irr::s32 idWaveParams = -1;
	irr::s32 idUVMax = -1;
	irr::s32 idWaveTint = -1;
};

class DuelBgCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float duelBgParams[4] = { 0.f, 1.6f, 0.f, 0.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idDuelBgParams = services->getPixelShaderConstantID("uDuelBgParams");
			idsResolved = true;
		}
		if(idDuelBgParams >= 0)
			services->setPixelShaderConstant(idDuelBgParams, duelBgParams, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idDuelBgParams = -1;
};

class SummonVfxCallback final : public irr::video::IShaderConstantSetCallBack {
public:
	float summonParams[4] = { 0.f, 1.6f, 0.f, 1.f };
	float summonCenter[4] = { 0.5f, 0.6f, 0.f, 0.75f };
	float summonColor[4] = { 1.f, 0.8f, 0.3f, 1.f };

	void OnSetConstants(irr::video::IMaterialRendererServices* services, irr::s32 /*userData*/) override {
		if(!idsResolved) {
			idSummonParams = services->getPixelShaderConstantID("uSummonParams");
			idSummonCenter = services->getPixelShaderConstantID("uSummonCenter");
			idSummonColor = services->getPixelShaderConstantID("uSummonColor");
			idsResolved = true;
		}
		if(idSummonParams >= 0) services->setPixelShaderConstant(idSummonParams, summonParams, 4);
		if(idSummonCenter >= 0) services->setPixelShaderConstant(idSummonCenter, summonCenter, 4);
		if(idSummonColor >= 0) services->setPixelShaderConstant(idSummonColor, summonColor, 4);
	}

private:
	bool idsResolved = false;
	irr::s32 idSummonParams = -1;
	irr::s32 idSummonCenter = -1;
	irr::s32 idSummonColor = -1;
};

struct ActiveShockwave {
	float centerU = 0.5f;
	float centerV = 0.5f; // 0 = abajo, 1 = arriba (espacio textura GL)
	double startSec = 0.0;
	float durationSec = 0.55f;
	float maxRadius = 0.72f;
	float strength = 0.036f;
	irr::video::SColor tint{ 255, 255, 210, 100 };
};

double ShaderNowSec() {
	static const auto t0 = std::chrono::steady_clock::now();
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// ============================================================================
// ESTADO GLOBAL DEL SISTEMA DE SHADERS Y POST-PROCESADO
// ============================================================================

struct ShaderState {
	irr::video::IVideoDriver* driver = nullptr;
	bool cardAttempted = false;
	irr::s32 cardMaterial = -1;
	CardShaderCallback* cardCallback = nullptr;
	irr::video::ITexture* dummyBlackTex = nullptr;

	// Post-procesado (Etapa 2)
	bool postAttempted = false;
	bool postReady = false;
	irr::s32 bloomExtractMat = -1;
	irr::s32 gaussianBlurMat = -1;
	irr::s32 bloomCompositeMat = -1;
	irr::s32 glassPanelMat = -1;
	irr::s32 menuBgMat = -1;
	irr::s32 cardDissolveMat = -1;
	irr::s32 shockwaveMat = -1;
	irr::s32 duelBgMat = -1;
	irr::s32 summonVfxMat = -1;
	BloomExtractCallback* bloomExtractCb = nullptr;
	GaussianBlurCallback* gaussianBlurCb = nullptr;
	BloomCompositeCallback* bloomCompositeCb = nullptr;
	GlassPanelCallback* glassPanelCb = nullptr;
	MenuBgCallback* menuBgCb = nullptr;
	CardDissolveCallback* cardDissolveCb = nullptr;
	ShockwaveCallback* shockwaveCb = nullptr;
	DuelBgCallback* duelBgCb = nullptr;
	SummonVfxCallback* summonVfxCb = nullptr;
	std::vector<ActiveShockwave> shockwaves;

	// Render targets gestionados por Irrlicht
	irr::u32 rtScreenW = 0;
	irr::u32 rtScreenH = 0;
	irr::u32 rtQuarterW = 0;
	irr::u32 rtQuarterH = 0;
	irr::video::ITexture* sceneCopyTex = nullptr;
	irr::video::ITexture* blurTexA = nullptr;
	irr::video::ITexture* blurTexB = nullptr;
	irr::video::ITexture* bloomTexA = nullptr;
	irr::video::ITexture* bloomTexB = nullptr;
	irr::u32 sceneCopyGLId = 0;
	bool backdropReady = false;
	bool glCopyChecked = false;
} S;

irr::video::ITexture* EnsureDummyBlackTexture(irr::video::IVideoDriver* driver) {
	if(S.dummyBlackTex)
		return S.dummyBlackTex;
	if(!driver)
		return nullptr;
	auto* img = driver->createImage(irr::video::ECF_A8R8G8B8, irr::core::dimension2du(2, 2));
	if(!img)
		return nullptr;
	img->fill(irr::video::SColor(255, 0, 0, 0));
	S.dummyBlackTex = driver->addTexture("fino_shader_black_2x2", img);
	img->drop();
	return S.dummyBlackTex;
}

void ResetForNewDriver(irr::video::IVideoDriver* driver) {
	if(S.driver == driver)
		return;
	S.driver = driver;
	S.cardAttempted = false;
	S.cardMaterial = -1;
	S.dummyBlackTex = nullptr;
	if(S.cardCallback) { S.cardCallback->drop(); S.cardCallback = nullptr; }

	S.postAttempted = false;
	S.postReady = false;
	S.bloomExtractMat = -1;
	S.gaussianBlurMat = -1;
	S.bloomCompositeMat = -1;
	S.glassPanelMat = -1;
	S.menuBgMat = -1;
	S.cardDissolveMat = -1;
	S.shockwaveMat = -1;
	S.duelBgMat = -1;
	S.summonVfxMat = -1;
	if(S.bloomExtractCb) { S.bloomExtractCb->drop(); S.bloomExtractCb = nullptr; }
	if(S.gaussianBlurCb) { S.gaussianBlurCb->drop(); S.gaussianBlurCb = nullptr; }
	if(S.bloomCompositeCb) { S.bloomCompositeCb->drop(); S.bloomCompositeCb = nullptr; }
	if(S.glassPanelCb) { S.glassPanelCb->drop(); S.glassPanelCb = nullptr; }
	if(S.menuBgCb) { S.menuBgCb->drop(); S.menuBgCb = nullptr; }
	if(S.cardDissolveCb) { S.cardDissolveCb->drop(); S.cardDissolveCb = nullptr; }
	if(S.shockwaveCb) { S.shockwaveCb->drop(); S.shockwaveCb = nullptr; }
	if(S.duelBgCb) { S.duelBgCb->drop(); S.duelBgCb = nullptr; }
	if(S.summonVfxCb) { S.summonVfxCb->drop(); S.summonVfxCb = nullptr; }
	S.shockwaves.clear();

	S.rtScreenW = S.rtScreenH = 0;
	S.rtQuarterW = S.rtQuarterH = 0;
	S.sceneCopyTex = S.blurTexA = S.blurTexB = S.bloomTexA = S.bloomTexB = nullptr;
	S.sceneCopyGLId = 0;
	S.backdropReady = false;
	S.glCopyChecked = false;
}

irr::s32 CompileGLSLMaterial(
	irr::video::IVideoDriver* driver,
	bool isGLES2,
	const char* label,
	const char* vsFile,
	const char* vsEmbedded,
	const char* fsFile,
	const char* fsBodyEmbedded,
	irr::video::IShaderConstantSetCallBack* cb,
	irr::video::E_MATERIAL_TYPE baseMat) {
	auto* gpu = driver->getGPUProgrammingServices();
	if(!gpu)
		return -1;
	const std::string fragEmbedded = isGLES2
		? (std::string("#version 100\nprecision mediump float;\n") + fsBodyEmbedded)
		: (std::string("#version 120\n") + fsBodyEmbedded);
	bool vsDisk = false, fsDisk = false;
	const std::string vsSrc = LoadShaderSource(vsFile, vsEmbedded, vsDisk);
	const std::string fsSrc = LoadShaderSource(fsFile, fragEmbedded.c_str(), fsDisk);

	const irr::s32 matId = gpu->addHighLevelShaderMaterial(
		vsSrc.c_str(), "main", irr::video::EVST_VS_2_0,
		fsSrc.c_str(), "main", irr::video::EPST_PS_2_0,
		cb, baseMat, 0);
	if(matId < 0) {
		epro::print("[fino_shaders] ERROR compilando {} (vsDisk={}, fsDisk={}).\n",
			label, vsDisk ? 1 : 0, fsDisk ? 1 : 0);
	} else {
		epro::print("[fino_shaders] Shader {} GPU listo (materialId={}, vsDisk={}, fsDisk={}).\n",
			label, matId, vsDisk ? 1 : 0, fsDisk ? 1 : 0);
	}
	return matId;
}

bool EnsurePostShaders(irr::video::IVideoDriver* driver) {
	if(!driver)
		return false;
	ResetForNewDriver(driver);
	if(S.postAttempted)
		return S.postReady;
	S.postAttempted = true;
	S.postReady = false;

	const auto drvType = driver->getDriverType();
	const bool isGL = (drvType == irr::video::EDT_OPENGL);
	const bool isGLES2 = (drvType == irr::video::EDT_OGLES2);
	if((!isGL && !isGLES2) || !driver->queryFeature(irr::video::EVDF_ARB_GLSL))
		return false;

	const char* postVertFile = isGLES2 ? "post_quad_gles2.vert" : "post_quad.vert";
	const char* postVertSrc = isGLES2 ? glsl::kPostQuadVertGLES2 : glsl::kPostQuadVertGL120;

	S.bloomExtractCb = new BloomExtractCallback();
	S.gaussianBlurCb = new GaussianBlurCallback();
	S.bloomCompositeCb = new BloomCompositeCallback();
	S.glassPanelCb = new GlassPanelCallback();
	S.menuBgCb = new MenuBgCallback();
	S.cardDissolveCb = new CardDissolveCallback();
	S.shockwaveCb = new ShockwaveCallback();
	S.duelBgCb = new DuelBgCallback();
	S.summonVfxCb = new SummonVfxCallback();

	S.bloomExtractMat = CompileGLSLMaterial(driver, isGLES2, "bloom_extract",
		postVertFile, postVertSrc, "bloom_extract.frag", glsl::kBloomExtractFragBody,
		S.bloomExtractCb, irr::video::EMT_SOLID);

	S.gaussianBlurMat = CompileGLSLMaterial(driver, isGLES2, "gaussian_blur",
		postVertFile, postVertSrc, "gaussian_blur.frag", glsl::kGaussianBlurFragBody,
		S.gaussianBlurCb, irr::video::EMT_SOLID);

	S.bloomCompositeMat = CompileGLSLMaterial(driver, isGLES2, "bloom_composite",
		postVertFile, postVertSrc, "bloom_composite.frag", glsl::kBloomCompositeFragBody,
		S.bloomCompositeCb, irr::video::EMT_TRANSPARENT_ADD_COLOR);

	S.glassPanelMat = CompileGLSLMaterial(driver, isGLES2, "glass_panel",
		postVertFile, postVertSrc, "glass_panel.frag", glsl::kGlassPanelFragBody,
		S.glassPanelCb, irr::video::EMT_TRANSPARENT_VERTEX_ALPHA);

	S.menuBgMat = CompileGLSLMaterial(driver, isGLES2, "menu_bg",
		postVertFile, postVertSrc, "menu_bg.frag", glsl::kMenuBgFragBody,
		S.menuBgCb, irr::video::EMT_SOLID);

	S.cardDissolveMat = CompileGLSLMaterial(driver, isGLES2, "card_dissolve",
		postVertFile, postVertSrc, "card_dissolve.frag", glsl::kCardDissolveFragBody,
		S.cardDissolveCb, irr::video::EMT_TRANSPARENT_VERTEX_ALPHA);

	S.shockwaveMat = CompileGLSLMaterial(driver, isGLES2, "shockwave",
		postVertFile, postVertSrc, "shockwave.frag", glsl::kShockwaveFragBody,
		S.shockwaveCb, irr::video::EMT_TRANSPARENT_VERTEX_ALPHA);

	S.duelBgMat = CompileGLSLMaterial(driver, isGLES2, "duel_bg",
		postVertFile, postVertSrc, "duel_bg.frag", glsl::kDuelBgFragBody,
		S.duelBgCb, irr::video::EMT_SOLID);

	S.summonVfxMat = CompileGLSLMaterial(driver, isGLES2, "summon_vfx",
		postVertFile, postVertSrc, "summon_vfx.frag", glsl::kSummonVfxFragBody,
		S.summonVfxCb, irr::video::EMT_TRANSPARENT_VERTEX_ALPHA);

	EnsureDummyBlackTexture(driver);
	S.postReady = (S.glassPanelMat >= 0);
	return S.postReady;
}

#if defined(__APPLE__) || defined(_WIN32) || defined(__linux__)
irr::u32 QueryCurrentFBOColorTextureName() {
	GLint texName = 0;
#if defined(_WIN32)
	using PFNGLGETFBOATTACH = void (APIENTRY *)(GLenum, GLenum, GLenum, GLint*);
	static PFNGLGETFBOATTACH fnGetAttach = nullptr;
	static bool lookedUp = false;
	if(!lookedUp) {
		lookedUp = true;
		fnGetAttach = reinterpret_cast<PFNGLGETFBOATTACH>(wglGetProcAddress("glGetFramebufferAttachmentParameteriv"));
		if(!fnGetAttach)
			fnGetAttach = reinterpret_cast<PFNGLGETFBOATTACH>(wglGetProcAddress("glGetFramebufferAttachmentParameterivEXT"));
	}
	if(fnGetAttach)
		fnGetAttach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &texName);
#else
	glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &texName);
#endif
	return texName > 0 ? static_cast<irr::u32>(texName) : 0u;
}

bool CopyBackbufferToTexture(irr::u32 glTexId, irr::u32 copyW, irr::u32 copyH) {
	if(glTexId == 0 || copyW == 0 || copyH == 0)
		return false;

	GLint prevActiveTex = GL_TEXTURE0;
	GLint prevBoundTex = 0;
	glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);

#if defined(_WIN32)
	using PFNGLACTIVETEXTURE = void (APIENTRY *)(GLenum);
	static PFNGLACTIVETEXTURE fnActiveTex = nullptr;
	static bool lookedUpActive = false;
	if(!lookedUpActive) {
		lookedUpActive = true;
		fnActiveTex = reinterpret_cast<PFNGLACTIVETEXTURE>(wglGetProcAddress("glActiveTexture"));
	}
	if(fnActiveTex)
		fnActiveTex(GL_TEXTURE0);
#else
	glActiveTexture(GL_TEXTURE0);
#endif

	glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBoundTex);
	glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(glTexId));
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, static_cast<GLsizei>(copyW), static_cast<GLsizei>(copyH));
	glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevBoundTex));

#if defined(_WIN32)
	if(fnActiveTex)
		fnActiveTex(static_cast<GLenum>(prevActiveTex));
#else
	glActiveTexture(static_cast<GLenum>(prevActiveTex));
#endif

	if(!S.glCopyChecked) {
		S.glCopyChecked = true;
		const GLenum err = glGetError();
		if(err != GL_NO_ERROR)
			epro::print("[fino_shaders] Aviso glCopyTexSubImage2D err=0x{:x} ({}x{}).\n", (unsigned)err, copyW, copyH);
	}
	return true;
}
#else
irr::u32 QueryCurrentFBOColorTextureName() { return 0; }
bool CopyBackbufferToTexture(irr::u32, irr::u32, irr::u32) { return false; }
#endif

void ReleasePostRenderTargets(irr::video::IVideoDriver* driver) {
	if(!driver)
		return;
	auto dropTex = [&](irr::video::ITexture*& t) {
		if(t) {
			driver->removeTexture(t);
			t = nullptr;
		}
	};
	dropTex(S.sceneCopyTex);
	dropTex(S.blurTexA);
	dropTex(S.blurTexB);
	dropTex(S.bloomTexA);
	dropTex(S.bloomTexB);
	S.sceneCopyGLId = 0;
	S.rtScreenW = S.rtScreenH = 0;
	S.rtQuarterW = S.rtQuarterH = 0;
	S.backdropReady = false;
}

bool EnsurePostRenderTargets(irr::video::IVideoDriver* driver, irr::u32 screenW, irr::u32 screenH) {
	if(!driver || screenW < 16 || screenH < 16)
		return false;
	if(!driver->queryFeature(irr::video::EVDF_RENDER_TO_TARGET))
		return false;
	if(driver->getDriverType() != irr::video::EDT_OPENGL)
		return false;

	if(S.sceneCopyTex && S.rtScreenW == screenW && S.rtScreenH == screenH && S.sceneCopyGLId != 0)
		return true;

	ReleasePostRenderTargets(driver);

	const irr::u32 qW = std::max<irr::u32>(64u, screenW / 4u);
	const irr::u32 qH = std::max<irr::u32>(64u, screenH / 4u);

	S.sceneCopyTex = driver->addRenderTargetTexture({ screenW, screenH }, "fino_post_scene", irr::video::ECF_A8R8G8B8);
	S.blurTexA = driver->addRenderTargetTexture({ qW, qH }, "fino_post_blur_a", irr::video::ECF_A8R8G8B8);
	S.blurTexB = driver->addRenderTargetTexture({ qW, qH }, "fino_post_blur_b", irr::video::ECF_A8R8G8B8);
	S.bloomTexA = driver->addRenderTargetTexture({ qW, qH }, "fino_post_bloom_a", irr::video::ECF_A8R8G8B8);
	S.bloomTexB = driver->addRenderTargetTexture({ qW, qH }, "fino_post_bloom_b", irr::video::ECF_A8R8G8B8);

	if(!S.sceneCopyTex || !S.blurTexA || !S.blurTexB || !S.bloomTexA || !S.bloomTexB) {
		ReleasePostRenderTargets(driver);
		return false;
	}

	// Consultar una unica vez el GLuint interno de sceneCopyTex sin romper cache de Irrlicht
	if(driver->setRenderTarget(S.sceneCopyTex, 0)) {
		S.sceneCopyGLId = QueryCurrentFBOColorTextureName();
		driver->setRenderTarget(static_cast<irr::video::ITexture*>(nullptr), 0);
	}
	if(S.sceneCopyGLId == 0) {
		epro::print("[fino_shaders] No se pudo obtener GLuint de sceneCopyTex; desactivando captura FBO.\n");
		ReleasePostRenderTargets(driver);
		return false;
	}

	S.rtScreenW = screenW;
	S.rtScreenH = screenH;
	S.rtQuarterW = qW;
	S.rtQuarterH = qH;
	epro::print("[fino_shaders] Post-FX FBOs listos (escena {}x{}, blur/bloom {}x{}, glTex={}).\n",
		screenW, screenH, qW, qH, S.sceneCopyGLId);
	return true;
}

void DrawNDCFullscreenQuad(irr::video::IVideoDriver* driver, irr::s32 matType, irr::video::ITexture* tex) {
	static const irr::video::S3DVertex verts[4] = {
		irr::video::S3DVertex(-1.f, -1.f, 0.f, 0.f, 0.f, 1.f, irr::video::SColor(255, 255, 255, 255), 0.f, 0.f),
		irr::video::S3DVertex( 1.f, -1.f, 0.f, 0.f, 0.f, 1.f, irr::video::SColor(255, 255, 255, 255), 1.f, 0.f),
		irr::video::S3DVertex(-1.f,  1.f, 0.f, 0.f, 0.f, 1.f, irr::video::SColor(255, 255, 255, 255), 0.f, 1.f),
		irr::video::S3DVertex( 1.f,  1.f, 0.f, 0.f, 0.f, 1.f, irr::video::SColor(255, 255, 255, 255), 1.f, 1.f),
	};
	static const irr::u16 idx[6] = { 0, 1, 2, 2, 1, 3 };

	irr::video::SMaterial m;
	m.Lighting = false;
	m.ZBuffer = irr::video::ECFN_DISABLED;
#if IRRLICHT_VERSION_MAJOR == 1 && IRRLICHT_VERSION_MINOR == 9
	m.ZWriteEnable = irr::video::E_ZWRITE::EZW_OFF;
#else
	m.ZWriteEnable = false;
#endif
	m.BackfaceCulling = false;
	m.TextureLayer[0].Texture = tex;
	m.TextureLayer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].BilinearFilter = true;
	m.TextureLayer[0].TrilinearFilter = false;
	m.MaterialType = static_cast<irr::video::E_MATERIAL_TYPE>(matType);

	driver->setMaterial(m);
	driver->drawIndexedTriangleList(verts, 4, idx, 2);
}

void RunGaussianPingPong(
	irr::video::IVideoDriver* driver,
	irr::video::ITexture* srcTex,
	irr::video::ITexture* dstA,
	irr::video::ITexture* dstB,
	float srcUVMaxX,
	float srcUVMaxY,
	float qW,
	float qH,
	float step1,
	float step2) {
	if(S.gaussianBlurMat < 0 || !S.gaussianBlurCb)
		return;
	const float invW = 1.f / std::max(1.f, qW);
	const float invH = 1.f / std::max(1.f, qH);

	// Pasada 1H: src -> dstB
	S.gaussianBlurCb->blurStep[0] = invW * step1 * srcUVMaxX;
	S.gaussianBlurCb->blurStep[1] = 0.f;
	S.gaussianBlurCb->blurStep[2] = srcUVMaxX;
	S.gaussianBlurCb->blurStep[3] = srcUVMaxY;
	driver->setRenderTarget(dstB, 0);
	DrawNDCFullscreenQuad(driver, S.gaussianBlurMat, srcTex);

	// Pasada 1V: dstB -> dstA
	S.gaussianBlurCb->blurStep[0] = 0.f;
	S.gaussianBlurCb->blurStep[1] = invH * step1;
	S.gaussianBlurCb->blurStep[2] = 1.f;
	S.gaussianBlurCb->blurStep[3] = 1.f;
	driver->setRenderTarget(dstA, 0);
	DrawNDCFullscreenQuad(driver, S.gaussianBlurMat, dstB);

	if(step2 <= 0.f)
		return;

	// Pasada 2H: dstA -> dstB (radio mas amplio para vidrio cremoso / halo suave)
	S.gaussianBlurCb->blurStep[0] = invW * step2;
	S.gaussianBlurCb->blurStep[1] = 0.f;
	S.gaussianBlurCb->blurStep[2] = 1.f;
	S.gaussianBlurCb->blurStep[3] = 1.f;
	driver->setRenderTarget(dstB, 0);
	DrawNDCFullscreenQuad(driver, S.gaussianBlurMat, dstA);

	// Pasada 2V: dstB -> dstA
	S.gaussianBlurCb->blurStep[0] = 0.f;
	S.gaussianBlurCb->blurStep[1] = invH * step2;
	S.gaussianBlurCb->blurStep[2] = 1.f;
	S.gaussianBlurCb->blurStep[3] = 1.f;
	driver->setRenderTarget(dstA, 0);
	DrawNDCFullscreenQuad(driver, S.gaussianBlurMat, dstB);
}

} // namespace

// ============================================================================
// API PUBLICA: SHADER DE CARTA 3D / FOIL (Etapa 1)
// ============================================================================

bool EnsureCardShader(irr::video::IVideoDriver* driver) {
	if(!driver)
		return false;
	ResetForNewDriver(driver);
	if(S.cardAttempted)
		return S.cardMaterial >= 0;

	S.cardAttempted = true;
	S.cardMaterial = -1;

	const auto drvType = driver->getDriverType();
	const bool isGL = (drvType == irr::video::EDT_OPENGL);
	const bool isGLES2 = (drvType == irr::video::EDT_OGLES2);
	if(!isGL && !isGLES2) {
		epro::print("[fino_shaders] Driver grafico no es OpenGL/GLES2; usando fallback fijo para cartas.\n");
		return false;
	}
	if(!driver->queryFeature(irr::video::EVDF_ARB_GLSL)) {
		epro::print("[fino_shaders] Driver sin soporte GLSL; usando fallback fijo para cartas.\n");
		return false;
	}

	S.cardCallback = new CardShaderCallback();
	S.cardCallback->isGLES2 = isGLES2;

	const irr::s32 matType = CompileGLSLMaterial(
		driver, isGLES2, "card_holo",
		isGLES2 ? "card_holo_gles2.vert" : "card_holo.vert",
		isGLES2 ? glsl::kCardVertGLES2 : glsl::kCardVertGL120,
		isGLES2 ? "card_holo_gles2.frag" : "card_holo.frag",
		glsl::kCardFragBody,
		S.cardCallback,
		irr::video::EMT_TRANSPARENT_VERTEX_ALPHA);

	if(matType < 0) {
		S.cardCallback->drop();
		S.cardCallback = nullptr;
		return false;
	}

	S.cardMaterial = matType;
	EnsureDummyBlackTexture(driver);
	return true;
}

irr::s32 GetCardMaterialType(irr::video::IVideoDriver* driver) {
	if(!EnsureCardShader(driver))
		return -1;
	return S.cardMaterial;
}

void SetCardParams(const CardParams& params) {
	if(S.cardCallback)
		S.cardCallback->current = params;
}

irr::video::SMaterial MakeCardMaterial(
	irr::video::IVideoDriver* driver,
	irr::video::ITexture* cardTex,
	irr::video::ITexture* foilTex,
	bool depthTest,
	bool depthWrite,
	bool backfaceCulling) {
	irr::video::SMaterial m;
	m.Lighting = false;
	m.ZBuffer = depthTest ? irr::video::ECFN_LESSEQUAL : irr::video::ECFN_DISABLED;
#if IRRLICHT_VERSION_MAJOR == 1 && IRRLICHT_VERSION_MINOR == 9
	m.ZWriteEnable = depthWrite ? irr::video::E_ZWRITE::EZW_ON : irr::video::E_ZWRITE::EZW_OFF;
#else
	m.ZWriteEnable = depthWrite;
#endif
	m.BackfaceCulling = backfaceCulling;
	m.AntiAliasing = irr::video::EAAM_FULL_BASIC;

	m.TextureLayer[0].Texture = cardTex;
	m.TextureLayer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].BilinearFilter = true;
	m.TextureLayer[0].TrilinearFilter = true;
	m.TextureLayer[0].AnisotropicFilter = 4;

	m.TextureLayer[1].Texture = foilTex ? foilTex : EnsureDummyBlackTexture(driver);
	m.TextureLayer[1].TextureWrapU = irr::video::ETC_REPEAT;
	m.TextureLayer[1].TextureWrapV = irr::video::ETC_REPEAT;
	m.TextureLayer[1].BilinearFilter = true;
	m.TextureLayer[1].TrilinearFilter = true;
	m.TextureLayer[1].AnisotropicFilter = 4;

	const irr::s32 matType = GetCardMaterialType(driver);
	if(matType >= 0)
		m.MaterialType = static_cast<irr::video::E_MATERIAL_TYPE>(matType);
	else
		m.MaterialType = irr::video::EMT_TRANSPARENT_VERTEX_ALPHA;

	return m;
}

// ============================================================================
// API PUBLICA: POST-PROCESADO GPU (BLOOM + GLASSMORPHISM) (Etapa 2)
// ============================================================================

void ProcessScenePostFX(irr::video::IVideoDriver* driver, bool applyDuelBloom, float bloomIntensity, bool applyShockwaves) {
	S.backdropReady = false;
	if(!driver || !EnsurePostShaders(driver))
		return;

	const auto scr = driver->getScreenSize();
	if(scr.Width < 16 || scr.Height < 16)
		return;
	if(!EnsurePostRenderTargets(driver, scr.Width, scr.Height))
		return;

	const auto texSz = S.sceneCopyTex->getSize();
	const irr::u32 copyW = std::min(scr.Width, texSz.Width);
	const irr::u32 copyH = std::min(scr.Height, texSz.Height);
	if(!CopyBackbufferToTexture(S.sceneCopyGLId, copyW, copyH))
		return;

	const float uvMaxX = (float)copyW / (float)std::max<irr::u32>(1u, texSz.Width);
	const float uvMaxY = (float)copyH / (float)std::max<irr::u32>(1u, texSz.Height);
	const float qW = (float)S.rtQuarterW;
	const float qH = (float)S.rtQuarterH;

	// 1) Generar backdrop difuminado para Glassmorphism (2 pasadas Gaussianas H+V sobre 1/4 res)
	if(S.gaussianBlurMat >= 0) {
		RunGaussianPingPong(driver, S.sceneCopyTex, S.blurTexA, S.blurTexB, uvMaxX, uvMaxY, qW, qH, 1.35f, 2.25f);
		S.backdropReady = true;
	}

	// 2) En duelo: extraer brillos + blur Gaussiano + composicion aditiva de Bloom sobre la escena MSAA
	const bool doBloom = applyDuelBloom && bloomIntensity > 0.005f
		&& S.bloomExtractMat >= 0 && S.gaussianBlurMat >= 0 && S.bloomCompositeMat >= 0
		&& S.bloomExtractCb && S.bloomCompositeCb;

	if(doBloom) {
		S.bloomExtractCb->bloomParams[0] = 1.f / (float)std::max<irr::u32>(1u, texSz.Width);
		S.bloomExtractCb->bloomParams[1] = 1.f / (float)std::max<irr::u32>(1u, texSz.Height);
		S.bloomExtractCb->bloomParams[2] = 0.68f; // umbral limpio: brillan auras, luces y foils, no el tablero oscuro
		S.bloomExtractCb->bloomParams[3] = 0.28f; // rodilla suave
		S.bloomExtractCb->uvAndSat[0] = uvMaxX;
		S.bloomExtractCb->uvAndSat[1] = uvMaxY;
		S.bloomExtractCb->uvAndSat[2] = 1.20f;
		S.bloomExtractCb->uvAndSat[3] = 0.f;

		driver->setRenderTarget(S.bloomTexA, 0);
		DrawNDCFullscreenQuad(driver, S.bloomExtractMat, S.sceneCopyTex);

		RunGaussianPingPong(driver, S.bloomTexA, S.bloomTexA, S.bloomTexB, 1.f, 1.f, qW, qH, 1.25f, 2.40f);
	}

	// Restaurar framebuffer principal (con su viewport completo)
	driver->setRenderTarget(static_cast<irr::video::ITexture*>(nullptr), 0);

	// 3) Ondas expansivas GPU con refraccion de pantalla y aberracion cromatica (preserva MSAA fuera del anillo)
	if(applyShockwaves && !S.shockwaves.empty() && S.shockwaveMat >= 0 && S.shockwaveCb) {
		const double now = ShaderNowSec();
		const float aspect = (float)scr.Width / (float)std::max<irr::u32>(1u, scr.Height);
		for(auto it = S.shockwaves.begin(); it != S.shockwaves.end();) {
			const float u = (float)((now - it->startSec) / std::max(0.05f, it->durationSec));
			if(u >= 1.f) {
				it = S.shockwaves.erase(it);
				continue;
			}
			const float ease = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
			const float radius = 0.025f + it->maxRadius * ease;
			const float ringW = 0.055f + 0.075f * (1.f - u * 0.45f);
			const float fadeIn = std::min(1.f, u / 0.08f);
			const float fadeOut = (1.f - u) * (1.f - u);
			const float fade = fadeIn * fadeOut;

			S.shockwaveCb->waveGeom[0] = it->centerU;
			S.shockwaveCb->waveGeom[1] = it->centerV;
			S.shockwaveCb->waveGeom[2] = radius;
			S.shockwaveCb->waveGeom[3] = aspect;

			S.shockwaveCb->waveParams[0] = ringW;
			S.shockwaveCb->waveParams[1] = it->strength;
			S.shockwaveCb->waveParams[2] = fade;
			S.shockwaveCb->waveParams[3] = it->strength * 0.36f;

			S.shockwaveCb->uvMax[0] = uvMaxX;
			S.shockwaveCb->uvMax[1] = uvMaxY;
			S.shockwaveCb->uvMax[2] = 0.f;
			S.shockwaveCb->uvMax[3] = 0.f;

			S.shockwaveCb->waveTint[0] = (float)it->tint.getRed() / 255.f;
			S.shockwaveCb->waveTint[1] = (float)it->tint.getGreen() / 255.f;
			S.shockwaveCb->waveTint[2] = (float)it->tint.getBlue() / 255.f;
			S.shockwaveCb->waveTint[3] = 0.58f;

			DrawNDCFullscreenQuad(driver, S.shockwaveMat, S.sceneCopyTex);
			++it;
		}
	}

	if(doBloom) {
		S.bloomCompositeCb->compParams[0] = 1.f / std::max(1.f, qW);
		S.bloomCompositeCb->compParams[1] = 1.f / std::max(1.f, qH);
		S.bloomCompositeCb->compParams[2] = bloomIntensity;
		S.bloomCompositeCb->compParams[3] = 0.38f;
		DrawNDCFullscreenQuad(driver, S.bloomCompositeMat, S.bloomTexA);
	}

	driver->setMaterial(irr::video::IdentityMaterial);
}

bool HasBackdropBlur() {
	return S.backdropReady && S.blurTexA != nullptr;
}

bool DrawGlassPanel(irr::video::IVideoDriver* driver, float x0, float y0, float x1, float y1, const GlassStyle& style) {
	if(!driver || x1 <= x0 || y1 <= y0 || style.alpha <= 0.002f)
		return true;
	if(!EnsurePostShaders(driver) || S.glassPanelMat < 0 || !S.glassPanelCb)
		return false;

	const auto scr = driver->getScreenSize();
	if(scr.Width < 2 || scr.Height < 2)
		return false;

	const float W = (float)scr.Width;
	const float H = (float)scr.Height;
	const float ndcX0 = (x0 / W) * 2.f - 1.f;
	const float ndcX1 = (x1 / W) * 2.f - 1.f;
	const float ndcY0 = 1.f - (y0 / H) * 2.f; // arriba en pantalla (+1)
	const float ndcY1 = 1.f - (y1 / H) * 2.f; // abajo en pantalla (-1)

	const irr::video::SColor white(255, 255, 255, 255);
	const irr::video::S3DVertex verts[4] = {
		irr::video::S3DVertex(ndcX0, ndcY0, 0.f, 0.f, 0.f, 1.f, white, 0.f, 0.f),
		irr::video::S3DVertex(ndcX1, ndcY0, 0.f, 0.f, 0.f, 1.f, white, 1.f, 0.f),
		irr::video::S3DVertex(ndcX0, ndcY1, 0.f, 0.f, 0.f, 1.f, white, 0.f, 1.f),
		irr::video::S3DVertex(ndcX1, ndcY1, 0.f, 0.f, 0.f, 1.f, white, 1.f, 1.f),
	};
	static const irr::u16 idx[6] = { 0, 1, 2, 2, 1, 3 };

	auto toNorm = [](irr::video::SColor c, float out[4]) {
		out[0] = (float)c.getRed() / 255.f;
		out[1] = (float)c.getGreen() / 255.f;
		out[2] = (float)c.getBlue() / 255.f;
		out[3] = (float)c.getAlpha() / 255.f;
	};

	const bool useBlur = HasBackdropBlur() && style.blurMix > 0.001f;
	S.glassPanelCb->rectSize[0] = x1 - x0;
	S.glassPanelCb->rectSize[1] = y1 - y0;
	S.glassPanelCb->rectSize[2] = style.cornerRadius;
	S.glassPanelCb->rectSize[3] = style.borderWidth;
	toNorm(style.tintTop, S.glassPanelCb->tintTop);
	toNorm(style.tintBottom, S.glassPanelCb->tintBot);
	toNorm(style.borderColor, S.glassPanelCb->borderCol);
	S.glassPanelCb->glassParams[0] = useBlur ? style.blurMix : 0.f;
	S.glassPanelCb->glassParams[1] = style.highlightStrength;
	S.glassPanelCb->glassParams[2] = style.alpha;
	S.glassPanelCb->glassParams[3] = style.vibrancy;

	irr::video::SMaterial m;
	m.Lighting = false;
	m.ZBuffer = irr::video::ECFN_DISABLED;
#if IRRLICHT_VERSION_MAJOR == 1 && IRRLICHT_VERSION_MINOR == 9
	m.ZWriteEnable = irr::video::E_ZWRITE::EZW_OFF;
#else
	m.ZWriteEnable = false;
#endif
	m.BackfaceCulling = false;
	m.TextureLayer[0].Texture = useBlur ? S.blurTexA : EnsureDummyBlackTexture(driver);
	m.TextureLayer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].BilinearFilter = true;
	m.TextureLayer[0].TrilinearFilter = false;
	m.MaterialType = static_cast<irr::video::E_MATERIAL_TYPE>(S.glassPanelMat);

	driver->setMaterial(m);
	driver->drawIndexedTriangleList(verts, 4, idx, 2);
	driver->setMaterial(irr::video::IdentityMaterial);
	return true;
}

bool DrawMenuBackground(
	irr::video::IVideoDriver* driver,
	float timeSec,
	float mouseNormX,
	float mouseNormY,
	bool buildBlurredBackdrop) {
	if(!driver || !EnsurePostShaders(driver) || S.menuBgMat < 0 || !S.menuBgCb)
		return false;
	const auto scr = driver->getScreenSize();
	if(scr.Width < 2 || scr.Height < 2)
		return false;

	S.menuBgCb->bgParams[0] = timeSec;
	S.menuBgCb->bgParams[1] = (float)scr.Width / (float)scr.Height;
	S.menuBgCb->bgParams[2] = std::max(-1.f, std::min(1.f, mouseNormX));
	S.menuBgCb->bgParams[3] = std::max(-1.f, std::min(1.f, mouseNormY));

	auto* dummy = EnsureDummyBlackTexture(driver);
	S.backdropReady = false;

	// Generar backdrop difuminado directo en 1/4 res (evita glCopyTexSubImage2D sobre backbuffer MSAA Retina)
	if(buildBlurredBackdrop && S.gaussianBlurMat >= 0 && EnsurePostRenderTargets(driver, scr.Width, scr.Height)) {
		driver->setRenderTarget(S.blurTexA, 0);
		DrawNDCFullscreenQuad(driver, S.menuBgMat, dummy);
		RunGaussianPingPong(driver, S.blurTexA, S.blurTexA, S.blurTexB, 1.f, 1.f, (float)S.rtQuarterW, (float)S.rtQuarterH, 1.85f, 0.f);
		driver->setRenderTarget(static_cast<irr::video::ITexture*>(nullptr), 0);
		S.backdropReady = true;
	}

	DrawNDCFullscreenQuad(driver, S.menuBgMat, dummy);
	driver->setMaterial(irr::video::IdentityMaterial);
	return true;
}

// ============================================================================
// API PUBLICA: SHADERS GPU DE EFECTOS DE DUELO (Etapa 10)
// ============================================================================

bool DrawCardDissolve(
	irr::video::IVideoDriver* driver,
	irr::video::ITexture* cardTex,
	const irr::core::vector2df corners[4],
	float progress,
	float hitFlash,
	float seed,
	bool invertY,
	irr::video::SColor edgeCore,
	irr::video::SColor edgeOuter) {
	if(!driver || !cardTex || !corners)
		return false;
	if(!EnsurePostShaders(driver) || S.cardDissolveMat < 0 || !S.cardDissolveCb)
		return false;

	const auto scr = driver->getScreenSize();
	if(scr.Width < 2 || scr.Height < 2)
		return false;

	const float W = (float)scr.Width;
	const float H = (float)scr.Height;
	const irr::video::SColor white(255, 255, 255, 255);
	const irr::core::vector2df uvs[4] = {
		{ 0.f, 0.f }, { 1.f, 0.f }, { 0.f, 1.f }, { 1.f, 1.f }
	};
	irr::video::S3DVertex verts[4];
	for(int i = 0; i < 4; ++i) {
		const float nx = (corners[i].X / W) * 2.f - 1.f;
		const float ny = 1.f - (corners[i].Y / H) * 2.f;
		verts[i] = irr::video::S3DVertex(nx, ny, 0.f, 0.f, 0.f, 1.f, white, uvs[i].X, uvs[i].Y);
	}
	static const irr::u16 idx[6] = { 0, 1, 2, 2, 1, 3 };

	S.cardDissolveCb->dissolveParams[0] = std::max(0.f, std::min(1.f, progress));
	S.cardDissolveCb->dissolveParams[1] = std::max(0.f, std::min(1.f, hitFlash));
	S.cardDissolveCb->dissolveParams[2] = seed;
	S.cardDissolveCb->dissolveParams[3] = invertY ? 1.f : 0.f;

	S.cardDissolveCb->edgeColorA[0] = (float)edgeCore.getRed() / 255.f;
	S.cardDissolveCb->edgeColorA[1] = (float)edgeCore.getGreen() / 255.f;
	S.cardDissolveCb->edgeColorA[2] = (float)edgeCore.getBlue() / 255.f;
	S.cardDissolveCb->edgeColorA[3] = 1.f;

	S.cardDissolveCb->edgeColorB[0] = (float)edgeOuter.getRed() / 255.f;
	S.cardDissolveCb->edgeColorB[1] = (float)edgeOuter.getGreen() / 255.f;
	S.cardDissolveCb->edgeColorB[2] = (float)edgeOuter.getBlue() / 255.f;
	S.cardDissolveCb->edgeColorB[3] = 1.f;

	irr::video::SMaterial m;
	m.Lighting = false;
	m.ZBuffer = irr::video::ECFN_DISABLED;
#if IRRLICHT_VERSION_MAJOR == 1 && IRRLICHT_VERSION_MINOR == 9
	m.ZWriteEnable = irr::video::E_ZWRITE::EZW_OFF;
#else
	m.ZWriteEnable = false;
#endif
	m.BackfaceCulling = false;
	m.TextureLayer[0].Texture = cardTex;
	m.TextureLayer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
	m.TextureLayer[0].BilinearFilter = true;
	m.TextureLayer[0].TrilinearFilter = false;
	m.MaterialType = static_cast<irr::video::E_MATERIAL_TYPE>(S.cardDissolveMat);

	driver->setMaterial(m);
	driver->drawIndexedTriangleList(verts, 4, idx, 2);
	driver->setMaterial(irr::video::IdentityMaterial);
	return true;
}

void TriggerShockwave(
	float centerNormX,
	float centerNormY,
	float durationSec,
	float maxRadius,
	float strength,
	irr::video::SColor tint) {
	if(S.shockwaves.size() >= 3)
		S.shockwaves.erase(S.shockwaves.begin());
	ActiveShockwave sw;
	sw.centerU = std::max(0.02f, std::min(0.98f, centerNormX));
	sw.centerV = std::max(0.02f, std::min(0.98f, 1.f - centerNormY)); // Y de pantalla (0=arriba) -> V de GL (0=abajo)
	sw.startSec = ShaderNowSec();
	sw.durationSec = std::max(0.15f, durationSec);
	sw.maxRadius = std::max(0.15f, maxRadius);
	sw.strength = std::max(0.005f, strength);
	sw.tint = tint;
	S.shockwaves.push_back(sw);
}

bool HasActiveShockwaves() {
	if(S.shockwaves.empty())
		return false;
	const double now = ShaderNowSec();
	for(const auto& sw : S.shockwaves) {
		if((now - sw.startSec) < (double)sw.durationSec)
			return true;
	}
	S.shockwaves.clear();
	return false;
}

void ClearShockwaves() {
	S.shockwaves.clear();
}

bool DrawDuelBackground(
	irr::video::IVideoDriver* driver,
	float timeSec,
	float turnBlend,
	float battlePulse) {
	if(!driver || !EnsurePostShaders(driver) || S.duelBgMat < 0 || !S.duelBgCb)
		return false;
	const auto scr = driver->getScreenSize();
	if(scr.Width < 2 || scr.Height < 2)
		return false;

	S.duelBgCb->duelBgParams[0] = timeSec;
	S.duelBgCb->duelBgParams[1] = (float)scr.Width / (float)scr.Height;
	S.duelBgCb->duelBgParams[2] = std::max(0.f, std::min(1.f, turnBlend));
	S.duelBgCb->duelBgParams[3] = std::max(0.f, std::min(1.f, battlePulse));

	DrawNDCFullscreenQuad(driver, S.duelBgMat, EnsureDummyBlackTexture(driver));
	driver->setMaterial(irr::video::IdentityMaterial);
	return true;
}

bool DrawSummonBackdrop(
	irr::video::IVideoDriver* driver,
	int kind,
	float timeSec,
	float centerNormX,
	float centerNormY,
	float masterAlpha,
	float burstFlash,
	float dimAlpha,
	irr::video::SColor tint) {
	if(!driver || masterAlpha <= 0.004f || !EnsurePostShaders(driver) || S.summonVfxMat < 0 || !S.summonVfxCb)
		return false;
	const auto scr = driver->getScreenSize();
	if(scr.Width < 2 || scr.Height < 2)
		return false;

	S.summonVfxCb->summonParams[0] = timeSec;
	S.summonVfxCb->summonParams[1] = (float)scr.Width / (float)scr.Height;
	S.summonVfxCb->summonParams[2] = (float)std::max(0, std::min(5, kind));
	S.summonVfxCb->summonParams[3] = std::max(0.f, std::min(1.f, masterAlpha));

	S.summonVfxCb->summonCenter[0] = std::max(0.05f, std::min(0.95f, centerNormX));
	S.summonVfxCb->summonCenter[1] = std::max(0.05f, std::min(0.95f, 1.f - centerNormY));
	S.summonVfxCb->summonCenter[2] = std::max(0.f, std::min(1.f, burstFlash));
	S.summonVfxCb->summonCenter[3] = std::max(0.f, std::min(1.f, dimAlpha));

	S.summonVfxCb->summonColor[0] = (float)tint.getRed() / 255.f;
	S.summonVfxCb->summonColor[1] = (float)tint.getGreen() / 255.f;
	S.summonVfxCb->summonColor[2] = (float)tint.getBlue() / 255.f;
	S.summonVfxCb->summonColor[3] = 1.0f;

	DrawNDCFullscreenQuad(driver, S.summonVfxMat, EnsureDummyBlackTexture(driver));
	driver->setMaterial(irr::video::IdentityMaterial);
	return true;
}

} // namespace shaders
} // namespace fino
} // namespace ygo

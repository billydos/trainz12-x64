#include "ShaderLoaderOpenGL.h"

#include <jet/GfxLanguage.h>
#include <jet/Texture.h>

#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

// The Cg runtime is shipped with the game. Only its C ABI is needed here.
using CGcontext = struct _CGcontext*;
using CGeffect = struct _CGeffect*;
using CGpass = struct _CGpass*;
using CGtechnique = struct _CGtechnique*;
using CGparameter = struct _CGparameter*;
extern "C" {
CGcontext cgCreateContext();
void cgDestroyContext(CGcontext);
void cgGLSetManageTextureParameters(CGcontext, int);
void cgGLRegisterStates(CGcontext);
void cgGLSetDebugMode(int);
int cgGLGetLatestProfile(int);
const char* cgGetProfileString(int);
CGeffect cgCreateEffectFromFile(CGcontext, const char*, const char**);
void cgDestroyEffect(CGeffect);
CGtechnique cgGetNamedTechnique(CGeffect, const char*);
int cgValidateTechnique(CGtechnique);
const char* cgGetTechniqueName(CGtechnique);
CGpass cgGetFirstPass(CGtechnique);
void cgSetPassState(CGpass);
void cgResetPassState(CGpass);
CGparameter cgGetNamedEffectParameter(CGeffect, const char*);
CGparameter cgGetArrayParameter(CGparameter, int);
void cgGLSetParameter1f(CGparameter, float);
void cgGLSetParameter2f(CGparameter, float, float);
void cgGLSetParameter3f(CGparameter, float, float, float);
void cgGLSetParameter4f(CGparameter, float, float, float, float);
void cgGLSetParameter1fv(CGparameter, const float*);
void cgGLSetParameter3fv(CGparameter, const float*);
void cgGLSetParameter4fv(CGparameter, const float*);
void cgGLSetMatrixParameterfc(CGparameter, const float*);
void cgGLSetMatrixParameterfr(CGparameter, const float*);
void cgGLSetMatrixParameterArrayfr(CGparameter, long, long, const float*);
void cgGLSetupSampler(CGparameter, unsigned);
}

namespace Jet {

// 0x1980..0x19e4: only the first pass is selected, even for a multipass effect.
class CGShaderTechniqueOpenGL final : public CGShaderTechnique {
public:
    explicit CGShaderTechniqueOpenGL(CGtechnique t) : technique(t) {}
    bool __cdecl BeginPass() override
    {
        pass = cgGetFirstPass(technique);
        return pass && ApplyPass();
    }
    bool __cdecl EndPass() override
    {
        cgResetPassState(pass);
        pass = nullptr;
        return true;
    }
    bool __cdecl ApplyPass() override { cgSetPassState(pass); return true; }
    bool __cdecl Slot3() override { return true; }  // 0x210f0
    int __cdecl IsValid() override { return technique != nullptr; }

private:
    CGtechnique technique;
    CGpass pass = nullptr;
};
JET_LAYOUT32(sizeof(CGShaderTechniqueOpenGL) == 12);

class CGShaderConstantOpenGL final : public CGShaderConstant {
public:
    explicit CGShaderConstantOpenGL(CGparameter p) : param(p) {}
    bool __cdecl Set1f(float x) const override { cgGLSetParameter1f(param, x); return true; }
    bool __cdecl Set2f(float x, float y) const override { cgGLSetParameter2f(param, x, y); return true; }
    bool __cdecl Set3f(float x, float y, float z) const override { cgGLSetParameter3f(param, x, y, z); return true; }
    bool __cdecl Set4f(float x, float y, float z, float w) const override
    {
        cgGLSetParameter4f(param, x, y, z, w);
        return true;
    }
    bool __cdecl SetArray1f(const float* v, int count, int first) const override
    {
        for (int i = 0; i < count; ++i) cgGLSetParameter1fv(cgGetArrayParameter(param, first + i), v + i);
        return true;
    }
    bool __cdecl SetArray3f(const float* v, int count, int first) const override
    {
        for (int i = 0; i < count; ++i) cgGLSetParameter3fv(cgGetArrayParameter(param, first + i), v + 3 * i);
        return true;
    }
    bool __cdecl SetArray4f(const float* v, int count, int first) const override
    {
        for (int i = 0; i < count; ++i) cgGLSetParameter4fv(cgGetArrayParameter(param, first + i), v + 4 * i);
        return true;
    }
    bool __cdecl SetMatrix4x4(const float* const m) const override { cgGLSetMatrixParameterfc(param, m); return true; }
    bool __cdecl SetMatrix4x4Transpose(const float* const m) const override { cgGLSetMatrixParameterfr(param, m); return true; }
    bool __cdecl SetMatrix4x4Index(const float* const m, unsigned index) const override
    {
        cgGLSetMatrixParameterfc(cgGetArrayParameter(param, index), m);
        return true;
    }
    bool __cdecl SetMatrix4x4Array(const float* m, unsigned first, unsigned count) const override
    {
        cgGLSetMatrixParameterArrayfr(param, first, count, m);
        return true;
    }
    bool __cdecl SetTexture(DisplayTexture* texture) const override
    {
        if (!texture) return false;
        cgGLSetupSampler(param, static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(texture->GetAPITexture())));
        return true;
    }
    int __cdecl IsValid() override { return param != nullptr; }

private:
    CGparameter param;
};
JET_LAYOUT32(sizeof(CGShaderConstantOpenGL) == 8);

// The context and its count are module globals at 0x3c330/4. The loader destructor
// frees the base caches; the caller explicitly unloads the effect through slot 3.
static CGcontext context;
static unsigned users;

class CGShaderLoaderOpenGL final : public CGShaderLoader {
public:
    bool __cdecl LoadEffect(const char* path, const char* const* defines) override  // 0x1480
    {
        if (effect || !path || !defines) return false;
        ++users;
        if (!context) {
            context = cgCreateContext();
            if (!context) return false;
            cgGLSetManageTextureParameters(context, 1);
            cgGLRegisterStates(context);
            cgGLSetDebugMode(0);
        }
        unsigned n = 0;
        while (defines[n]) ++n;
        const unsigned pairs = n / 2;
        std::vector<String> values(pairs + 2);
        std::vector<const char*> args(pairs + 3);
        alignas(String) unsigned char storage[sizeof(String)];
        for (int i = 0; i < 2; ++i) {
            String* profile = GetProfile(reinterpret_cast<String*>(storage), i * 2);
            const char* name = *profile;
            if (!*name || !std::strcmp(name, i ? "gp4fp" : "gp4vp")) name = i ? "fp40" : "vp40";
            values[i].Setf(i ? "-DSPEEDTREE_PIXEL_PROFILE=%s" : "-DSPEEDTREE_VERTEX_PROFILE=%s", name);
            profile->~String();
        }
        for (unsigned i = 0; i < pairs; ++i) values[i + 2].Setf("-D%s=%s", defines[2 * i], defines[2 * i + 1]);
        for (unsigned i = 0; i < values.size(); ++i) args[i] = values[i];
        effect = cgCreateEffectFromFile(context, path, args.data());
        return effect != nullptr;
    }
    String* __cdecl GetProfile(String* result, int stage) override  // 0x17f0
    {
        return ::new (result) String(LatestProfile(stage));
    }
    void UnloadEffect() override  // 0x1790
    {
        cgDestroyEffect(effect);
        effect = nullptr;
        if (context && users && --users == 0) {
            cgDestroyContext(context);
            context = nullptr;
        }
    }
    CGShaderTechnique* CreateTechnique(const char* name) override  // 0x1850
    {
        if (!effect) {
            lastError.Setf("Cannot create technique[%s] - No effect loaded.", name);
            return nullptr;
        }
        const auto tech = cgGetNamedTechnique(effect, name);
        if (!tech) lastError.Setf("Cannot find technique named [%s]", name);
        else if (!cgValidateTechnique(tech)) lastError.Setf("Technique validation failed for [%s]", cgGetTechniqueName(tech));
        else return new CGShaderTechniqueOpenGL(tech);
        return nullptr;
    }
    CGShaderConstant* CreateConstant(const char* name) override  // 0x1900
    {
        if (!effect) {
            lastError.Setf("Cannot create constant[%s] - No effect loaded.", name);
            return nullptr;
        }
        const auto param = cgGetNamedEffectParameter(effect, name);
        if (param) return new CGShaderConstantOpenGL(param);
        lastError.Setf("Failed to find shader constant [%s]", name);
        return nullptr;
    }

private:
    static const char* LatestProfile(int stage)
    {
        constexpr int profiles[] = {8, 10, 9};  // vertex, geometry, fragment
        if (static_cast<unsigned>(stage) >= 3) return "";
        const char* profile = cgGetProfileString(cgGLGetLatestProfile(profiles[stage]));
        return profile ? profile : "";
    }
    CGeffect effect = nullptr;
};
JET_LAYOUT32(sizeof(CGShaderLoaderOpenGL) == 0x24);

}  // namespace Jet

Jet::CGShaderLoader* __cdecl CreateShaderLoaderOpenGL()
{
    return new Jet::CGShaderLoaderOpenGL;
}

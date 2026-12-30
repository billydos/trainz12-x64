#pragma once

namespace Jet {
class CGShaderLoader;
}

// A loader owned by the caller (delete through CGShaderLoader's virtual destructor).
Jet::CGShaderLoader* __cdecl CreateShaderLoaderOpenGL();

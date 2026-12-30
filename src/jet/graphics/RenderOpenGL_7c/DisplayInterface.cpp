#include "DisplayInterface.h"
#include "OpenGLExtensions.h"

namespace Jet {

bool __cdecl DisplayInterfaceOpenGL::HasExtension(const char* list, const char* name) const
{
    return GL::HasExtension(list, name);
}

bool __cdecl DisplayInterfaceOpenGL::IsExtensionSupported(const char* name) const
{
    if (!extensions) extensions = GL::ExtensionString();
    return HasExtension(extensions, name);
}

}  // namespace Jet

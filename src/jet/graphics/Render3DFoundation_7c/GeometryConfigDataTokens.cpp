#include "GeometryConfigDataTokens.h"

namespace Jet::GeometryConfigDataTokens {

#define CONFIG_TOKEN(name, text) const PString name(text);
#define INTERNAL_TOKEN CONFIG_TOKEN
#include "GeometryConfigDataTokens.inc"
#undef INTERNAL_TOKEN
#undef CONFIG_TOKEN

}

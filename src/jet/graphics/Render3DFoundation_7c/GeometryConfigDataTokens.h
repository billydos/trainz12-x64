#pragma once

#include <jet/PString.h>

namespace Jet::GeometryConfigDataTokens {

#define CONFIG_TOKEN(name, text) extern const PString name;
#define INTERNAL_TOKEN CONFIG_TOKEN
#include "GeometryConfigDataTokens.inc"
#undef INTERNAL_TOKEN
#undef CONFIG_TOKEN

}

#pragma once

namespace Jet {
class Display;
class VertexProgram;
class VertexType;

namespace GL {
void RegisterVertexPrograms();
VertexProgram* __cdecl CreateVertexProgram(Display* display, VertexType* type);
void InstallVertexProgramSlots(void** table);
}  // namespace GL
}  // namespace Jet

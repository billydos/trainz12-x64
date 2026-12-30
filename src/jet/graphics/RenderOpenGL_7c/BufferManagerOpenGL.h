#pragma once

namespace Jet {
class Options;
class VertexType;

namespace GL {
void RegisterBufferManagers();
void* CreateBufferManager(void* display, const Options* options);
void UnbindIndices();
bool HasVertexAttributePointer();
void BindVertexAttribute(unsigned index, int size, unsigned type, unsigned char normalized, int stride, const void* pointer);

// The base pointer is client memory on NoHardware, a byte offset (including zero) on ARB.
void SetArrays(void* context, unsigned mask);
bool BindStream(void* display, const VertexType* type, unsigned stream, const void* base, bool enable);
}  // namespace GL
}  // namespace Jet

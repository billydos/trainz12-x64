#include <jet/DebugInterface.h>

// 0x1db0: the camera ring is registered before the module strings and released after them.
#pragma warning(disable : 4073)
#pragma init_seg(lib)

namespace Jet {

bool DebugAccess::portalState = true;

// The signed flag index has only an upper bound. Keep the preceding words at 0x43b4 and 0x43b8.
#pragma section(".data$dia", read, write)
#pragma section(".data$dib", read, write)
#pragma section(".data$dic", read, write)
#pragma section(".data$did", read, write)
#pragma section(".data$die", read, write)
__declspec(allocate(".data$dia")) __declspec(align(8)) bool DebugAccess::portalDebugMode;
__declspec(allocate(".data$dib")) bool DebugAccess::wireOnTexture;
__declspec(allocate(".data$dic")) bool DebugAccess::globalBoundingVolumes;
__declspec(allocate(".data$did")) unsigned long DebugAccess::boundingVolumeMask;
__declspec(allocate(".data$die")) int DebugAccess::controlFlags[10];
FastDynamicArray<DebugResetCamera*, 13> DebugAccess::resetCameraArray;

DebugAccess::DebugAccess() = default;
DebugAccess::DebugAccess(const DebugAccess&) = default;
DebugAccess& DebugAccess::operator=(const DebugAccess&) = default;
DebugAccess::~DebugAccess() = default;

void __cdecl DebugAccess::SetPortalState(bool state) { portalState = state; }
bool __cdecl DebugAccess::TogglePortalState() { return portalState = !portalState; }
bool __cdecl DebugAccess::GetPortalState() { return portalState; }
void __cdecl DebugAccess::SetPortalDebugMode(bool state) { portalDebugMode = state; }
bool __cdecl DebugAccess::TogglePortalDebugMode() { return portalDebugMode = !portalDebugMode; }
bool __cdecl DebugAccess::GetPortalDebugMode() { return portalDebugMode; }
void __cdecl DebugAccess::SetWireOnTexture(bool state) { wireOnTexture = state; }
bool __cdecl DebugAccess::ToggleWireOnTexture() { return wireOnTexture = !wireOnTexture; }
bool __cdecl DebugAccess::GetWireOnTexture() { return wireOnTexture; }
void __cdecl DebugAccess::SetGlobalBoundingVolumes(bool state) { globalBoundingVolumes = state; }
bool __cdecl DebugAccess::ToggleGlobalBoundingVolumes() { return globalBoundingVolumes = !globalBoundingVolumes; }
bool __cdecl DebugAccess::GetGlobalBoundingVolumes() { return globalBoundingVolumes; }
void __cdecl DebugAccess::SetBoundingVolumeMask(unsigned long mask) { boundingVolumeMask = mask; }
unsigned long __cdecl DebugAccess::GetBoundingVolumeMask() { return boundingVolumeMask; }
bool __cdecl DebugAccess::CheckBoundingVolumeMask(unsigned long mask) { return (boundingVolumeMask & mask) != 0; }

void __cdecl DebugAccess::SetControlFlag(int index, int value)
{
    if (index < 10) controlFlags[index] = value;
}

int __cdecl DebugAccess::GetControlFlag(int index)
{
    return index < 10 ? controlFlags[index] : 0;
}

void __cdecl DebugAccess::AddResetCameraObject(DebugResetCamera* camera)
{
    resetCameraArray.AddUnique(camera);
}

void __cdecl DebugAccess::RemoveResetCameraObject(DebugResetCamera* camera)
{
    resetCameraArray.Remove(resetCameraArray.Find(camera));
}

DebugResetCamera::DebugResetCamera() = default;
DebugResetCamera::DebugResetCamera(const DebugResetCamera&) = default;
DebugResetCamera& DebugResetCamera::operator=(const DebugResetCamera&) = default;

// 0x1520: both default callbacks and the plugin entry share a single ret.
void __cdecl DebugResetCamera::ResetCamera() {}
void __cdecl DebugResetCamera::ResetCamera(const Vector3&, const Vector3&) {}
extern "C" void __cdecl JetGetPluginsDebugInterface() {}

}  // namespace Jet

#pragma once

#include <jet/FastDynamicArray.h>

#if defined(JET_DEBUG_INTERFACE_BUILD)
#define JET_DEBUG_INTERFACE_IMPORT
// Export the destructor explicitly so MSVC emits vector as well as scalar deletion in slot 0.
#define JET_DEBUG_INTERFACE_DTOR __declspec(dllexport)
#else
#define JET_DEBUG_INTERFACE_IMPORT __declspec(dllimport)
#define JET_DEBUG_INTERFACE_DTOR __declspec(dllimport)
#endif

namespace Jet {

class Vector3;

class DebugResetCamera {
public:
    DebugResetCamera();
    DebugResetCamera(const DebugResetCamera&);
    DebugResetCamera& operator=(const DebugResetCamera&);

    // MSVC reverses overloads: DebugSupport calls slot 0 with vectors, slot 1 without.
    virtual void __cdecl ResetCamera();
    virtual void __cdecl ResetCamera(const Vector3& position, const Vector3& direction);
};
JET_LAYOUT32(sizeof(DebugResetCamera) == 4);

class DebugAccess {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    DebugAccess(const DebugAccess&);
    DebugAccess& operator=(const DebugAccess&);

    void __cdecl AddResetCameraObject(DebugResetCamera* camera);
    void __cdecl RemoveResetCameraObject(DebugResetCamera* camera);

    static void __cdecl SetPortalState(bool state);
    static bool __cdecl TogglePortalState();
    static bool __cdecl GetPortalState();
    static void __cdecl SetPortalDebugMode(bool state);
    static bool __cdecl TogglePortalDebugMode();
    static bool __cdecl GetPortalDebugMode();
    static void __cdecl SetWireOnTexture(bool state);
    static bool __cdecl ToggleWireOnTexture();
    static bool __cdecl GetWireOnTexture();
    static void __cdecl SetGlobalBoundingVolumes(bool state);
    static bool __cdecl ToggleGlobalBoundingVolumes();
    static bool __cdecl GetGlobalBoundingVolumes();
    static void __cdecl SetBoundingVolumeMask(unsigned long mask);
    static unsigned long __cdecl GetBoundingVolumeMask();
    static bool __cdecl CheckBoundingVolumeMask(unsigned long mask);
    static void __cdecl SetControlFlag(int index, int value);
    static int __cdecl GetControlFlag(int index);

protected:
    friend class DebugRender;
    friend class Cell;
    JET_DEBUG_INTERFACE_IMPORT DebugAccess();
    JET_DEBUG_INTERFACE_DTOR virtual ~DebugAccess();

    static JET_DEBUG_INTERFACE_IMPORT bool portalState;
    static JET_DEBUG_INTERFACE_IMPORT bool portalDebugMode;
    static JET_DEBUG_INTERFACE_IMPORT bool wireOnTexture;
    static JET_DEBUG_INTERFACE_IMPORT bool globalBoundingVolumes;
    static JET_DEBUG_INTERFACE_IMPORT unsigned long boundingVolumeMask;
    static JET_DEBUG_INTERFACE_IMPORT int controlFlags[10];
    static JET_DEBUG_INTERFACE_IMPORT FastDynamicArray<DebugResetCamera*, 13> resetCameraArray;
};
JET_LAYOUT32(sizeof(DebugAccess) == 4);

}  // namespace Jet

#undef JET_DEBUG_INTERFACE_DTOR
#undef JET_DEBUG_INTERFACE_IMPORT

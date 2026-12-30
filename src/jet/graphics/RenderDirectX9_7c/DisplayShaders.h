#pragma once

#include "RenderDirectX9.h"

// The game uses D3DX9_42, not the current DirectX SDK's import library.
struct ID3DXBuffer : IUnknown {
    virtual void* WINAPI GetBufferPointer() = 0;
    virtual DWORD WINAPI GetBufferSize() = 0;
};

namespace Jet::DX9 {

HRESULT AssembleShader(const AnsiString& text, ID3DXBuffer** code, ID3DXBuffer** errors, DWORD flags);

}

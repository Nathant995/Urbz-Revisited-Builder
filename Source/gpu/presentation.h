#pragma once
#include <dxgi1_2.h>
namespace uwp {
// Only the render thread calls these. Release all back-buffer references and drain the GPU before resize.
HRESULT ResizeSurface(IDXGISwapChain1* swap, UINT w, UINT h);
HRESULT PresentSurface(IDXGISwapChain1* swap, bool vsync);
HRESULT SurfaceStatus() noexcept;
}

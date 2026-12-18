#pragma once
#if defined(XBE_UWP)
#include <dxgi1_2.h>
namespace uwp {
// Publish physical pixels from the window thread before starting the renderer and after size/DPI changes.
void SetPixels(UINT width, UINT height);
bool Pixels(UINT& width, UINT& height);
HRESULT CreateSwap(IDXGIFactory2* factory, IUnknown* queue, IUnknown* coreWindow,
                   const DXGI_SWAP_CHAIN_DESC1& desc, IDXGISwapChain1** result);
}
#endif

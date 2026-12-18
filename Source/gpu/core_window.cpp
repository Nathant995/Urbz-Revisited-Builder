#if defined(XBE_UWP)
#include "gpu/core_window.h"
#include <atomic>
#include <cstdint>
namespace uwp {
static std::atomic<uint64_t> size{};
void SetPixels(UINT width, UINT height) {
    size.store((uint64_t(width) << 32) | height);
}
bool Pixels(UINT& width, UINT& height) {
    const auto pair = size.load();
    width = UINT(pair >> 32);
    height = UINT(pair);
    return width && height;
}
HRESULT CreateSwap(IDXGIFactory2* factory, IUnknown* queue, IUnknown* coreWindow,
                   const DXGI_SWAP_CHAIN_DESC1& desc, IDXGISwapChain1** result) {
    if (!result) return E_POINTER;
    *result = nullptr;
    if (!factory || !queue || !coreWindow) return E_POINTER;
    if (!desc.Width || !desc.Height) return E_INVALIDARG;
    return factory->CreateSwapChainForCoreWindow(queue, coreWindow, &desc, nullptr, result);
}
}
#endif

#include "gpu/presentation.h"
#include "core/diag.h"
#include "gpu/core_window.h"
#include "uwp/host.h"
#include <atomic>
namespace uwp {
static std::atomic<HRESULT> status{S_OK};
HRESULT SurfaceStatus() noexcept { return status.load(); }
HRESULT ResizeSurface(IDXGISwapChain1* swap, UINT w, UINT h) {
    if (!swap) return E_POINTER;
    if (!w || !h || !CanPresent()) return S_FALSE;
    HRESULT hr = swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0);
    status = hr;
    return hr;
}
HRESULT PresentSurface(IDXGISwapChain1* swap, bool vsync) {
    if (!swap) return E_POINTER;
    if (!CanPresent()) { ++diag::hidden; status = S_FALSE; return S_FALSE; }
    // Keep foreground vsync unchanged; do not block on a background compositor.
    HRESULT hr = swap->Present(vsync ? 1u : 0u, HasFocus() ? 0u : DXGI_PRESENT_DO_NOT_WAIT);
    status = hr; // retain the raw result even when the caller treats it as a skipped frame
    if (hr == S_OK) ++diag::presented;
    else if (hr == DXGI_ERROR_WAS_STILL_DRAWING) ++diag::busy;
    else if (hr == DXGI_STATUS_OCCLUDED) ++diag::occluded;
    else ++diag::other_results;
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING || hr == DXGI_STATUS_OCCLUDED) hr = S_FALSE;
    return hr;
}
}

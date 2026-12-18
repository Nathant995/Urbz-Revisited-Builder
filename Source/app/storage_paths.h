#pragma once
#include "app/app.h"
#if defined(XBE_UWP)
namespace uwp {
std::filesystem::path InstallRoot();
std::filesystem::path LocalRoot();
}
#endif
namespace app {
inline std::filesystem::path PackageRoot() {
#if defined(XBE_UWP)
    return uwp::InstallRoot();
#else
    return ExeDir();
#endif
}
inline std::filesystem::path StateRoot() {
#if defined(XBE_UWP)
    return uwp::LocalRoot();
#else
    return ExeDir();
#endif
}
}

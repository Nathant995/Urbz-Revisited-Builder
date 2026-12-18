#pragma once
#include <atomic>
#include <cstdint>

namespace streamstats {
// All totals count actual work, apart from resident memory gauges and the lot ID.
inline std::atomic<uint64_t> hits{}, misses{}, ahead{}, predicted{}, aheadUsed{}, predictedUsed{}, discErrors{};
inline std::atomic<uint64_t> lot{}, visits{}, shaderWarm{}, shaderHits{}, psoWarm{}, psoHits{}, psoRejected{};
inline std::atomic<uint64_t> shaderWrites{}, psoWrites{}, skipped{}, corrupt{}, textureReuse{}, textureNew{}, poolBytes{};
}

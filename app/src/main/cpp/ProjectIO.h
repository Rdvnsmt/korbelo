#pragma once

#include "Scene.h"
#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mb {

class ProjectIO {
public:
    static std::vector<uint8_t> serialize(const Scene& scene, const CameraState& cam);
    static bool deserialize(const uint8_t* data, size_t size, Scene& outScene, CameraState& outCam);
};

} // namespace mb

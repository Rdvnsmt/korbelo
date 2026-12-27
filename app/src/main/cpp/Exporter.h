#pragma once

#include "Scene.h"
#include "Types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mb {

class Exporter {
public:
    static std::string exportOBJ(const Scene& scene, const ExportOptions& opts = {});
    static std::vector<uint8_t> exportGLB(const Scene& scene, const ExportOptions& opts = {});
};

} // namespace mb

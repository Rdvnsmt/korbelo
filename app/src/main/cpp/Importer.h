#pragma once

#include "Mesh.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mb {

enum class ImportError : int32_t {
    OK = 0,
    INVALID_OR_UNSUPPORTED = 1,
    EMPTY_GEOMETRY = 2,
    TOO_HIGH_POLY = 3,
    EXTERNAL_BUFFER_UNSUPPORTED = 4
};

struct ImportedObject {
    std::string name;
    EditableMesh mesh;
};

struct ImportResult {
    ImportError error = ImportError::OK;
    std::vector<ImportedObject> objects;
};

class Importer {
public:
    static constexpr size_t kMaxFileBytes = 64u * 1024u * 1024u;
    static constexpr size_t kMaxVertices = 250000u;
    static constexpr size_t kMaxFaces = 250000u;

    static ImportResult importFromMemory(
        const uint8_t* data,
        size_t size,
        const std::string& filenameHint = "",
        const uint8_t* baseColorRgba = nullptr,
        int baseColorW = 0,
        int baseColorH = 0
    );
};

} // namespace mb

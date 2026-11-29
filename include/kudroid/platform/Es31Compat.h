#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kudroid {

// GLES 3.1 compatibility for a 3.0 host driver.

enum class ShaderDowngrade {
    NotApplicable,  // not a 3.1/3.2 shader; left as is
    Downgraded,     // rewritten to "#version 300 es"
    Unsupported,    // needs a real 3.1 feature; left as is
};

struct Es31BufferBinding {
    std::string blockName;
    unsigned binding = 0;
    std::uint32_t elementBytes = 0;
    std::uint32_t maxElements = 0;
};

struct Es31UniformBinding {
    std::string name;
    unsigned binding = 0;
};

struct Es31DowngradeResult {
    ShaderDowngrade status = ShaderDowngrade::NotApplicable;
    std::vector<Es31BufferBinding> ssboBindings;
    std::vector<Es31UniformBinding> uboBindings;
    std::vector<Es31UniformBinding> samplerBindings;
};

// Rewrites `source` in place when it is a 3.1/3.2 shader expressible in 3.0,
// including read-only std430 storage blocks whose layout matches std140.
Es31DowngradeResult gles31_downgrade_shader(std::string& source,
                                            std::uint32_t maxUniformBlockBytes);
ShaderDowngrade gles31_downgrade_shader(std::string& source);

// First token that makes a shader impossible to express in 3.0, or nullptr.
const char* gles31_unsupported_feature(std::string_view source);

// Preserve the actual backend version and its feature limits.
const char* gles31_advertise_version(const char* value, unsigned name);

// True when `pkg` is listed in `listText` (one package per line, '#' starts a comment).
bool gles31_package_listed(std::string_view listText, std::string_view pkg);

}  // namespace

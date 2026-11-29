#include "kudroid/platform/Es31Compat.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace kudroid {
namespace {

bool is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_ident(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

bool has_word(std::string_view text, std::string_view word) {
    for (size_t at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1)) {
        const bool leftOk = at == 0 || !is_ident(text[at - 1]);
        const size_t end = at + word.size();
        const bool rightOk = end >= text.size() || !is_ident(text[end]);
        if (leftOk && rightOk) return true;
    }
    return false;
}

bool has_text(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// Position just past the leading "#version 3x0 es" token, or npos when the shader
// does not start with one. Leading blank space is allowed.
size_t version_token_end(std::string_view source, size_t* begin) {
    size_t at = 0;
    while (at < source.size() && (source[at] == ' ' || source[at] == '\t' ||
                                  source[at] == '\r' || source[at] == '\n')) {
        ++at;
    }
    for (std::string_view tag : {std::string_view("#version 310 es"),
                                 std::string_view("#version 320 es")}) {
        if (source.compare(at, tag.size(), tag) == 0) {
            const size_t end = at + tag.size();
            if (end < source.size() && is_ident(source[end])) return std::string_view::npos;
            *begin = at;
            return end;
        }
    }
    return std::string_view::npos;
}

// Strip // and /* */ comments while preserving line structure for feature checks.
std::string strip_glsl_comments(std::string_view source) {
    std::string out;
    out.reserve(source.size());
    const size_t n = source.size();
    for (size_t i = 0; i < n;) {
        if (i + 1 < n && source[i] == '/' && source[i + 1] == '/') {
            i += 2;
            while (i < n && source[i] != '\n') ++i;
            out.push_back(' ');
            continue;
        }
        if (i + 1 < n && source[i] == '/' && source[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(source[i] == '*' && source[i + 1] == '/')) {
                if (source[i] == '\n') out.push_back('\n');
                ++i;
            }
            if (i + 1 < n) i += 2;
            out.push_back(' ');
            continue;
        }
        out.push_back(source[i++]);
    }
    return out;
}

const char* non_buffer_unsupported_feature_clean(std::string_view clean) {
    if (has_text(clean, "local_size_")) return "compute";
    for (const char* image : {"image2D", "image3D", "imageCube", "image2DArray", "imageBuffer"}) {
        if (has_text(clean, image)) return "image";
    }
    if (has_word(clean, "atomic_uint") || has_text(clean, "atomicCounter") ||
        has_word(clean, "atomicAdd") || has_word(clean, "atomicMax") ||
        has_word(clean, "atomicMin") || has_word(clean, "atomicExchange")) {
        return "atomic";
    }
    if (has_word(clean, "textureGather") || has_word(clean, "textureGatherOffset") ||
        has_word(clean, "textureGatherOffsets")) {
        return "textureGather";
    }
    for (const char* type : {"samplerCubeArray", "samplerBuffer", "sampler2DMS",
                             "sampler2DMSArray", "samplerCubeArrayShadow"}) {
        if (has_word(clean, type)) return "sampler";
    }
    return nullptr;
}

enum class TokKind { Ident, Number, Punct };

struct Token {
    TokKind kind = TokKind::Punct;
    size_t start = 0;
    size_t end = 0;
    std::string_view text;
};

std::vector<Token> tokenize(std::string_view src) {
    std::vector<Token> out;
    size_t i = 0;
    const size_t n = src.size();
    bool lineStart = true;
    while (i < n) {
        const char c = src[i];
        if (c == '\n') {
            lineStart = true;
            ++i;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            ++i;
            continue;
        }
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            i += 2;
            while (i < n && src[i] != '\n') ++i;
            continue;
        }
        if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
                if (src[i] == '\n') lineStart = true;
                ++i;
            }
            if (i + 1 < n) i += 2;
            continue;
        }
        if (lineStart && c == '#') {
            while (i < n && src[i] != '\n') {
                if (src[i] == '\\' && i + 1 < n) i += 2;
                else ++i;
            }
            continue;
        }
        lineStart = false;
        if (is_ident_start(c)) {
            const size_t s = i++;
            while (i < n && is_ident(src[i])) ++i;
            out.push_back({TokKind::Ident, s, i, src.substr(s, i - s)});
            continue;
        }
        if (c >= '0' && c <= '9') {
            const size_t s = i++;
            while (i < n && (is_ident(src[i]) || src[i] == '.')) ++i;
            out.push_back({TokKind::Number, s, i, src.substr(s, i - s)});
            continue;
        }
        // Multi-char operators relevant to write-detection.
        if (i + 2 < n && ((c == '<' && src[i + 1] == '<' && src[i + 2] == '=') ||
                          (c == '>' && src[i + 1] == '>' && src[i + 2] == '='))) {
            out.push_back({TokKind::Punct, i, i + 3, src.substr(i, 3)});
            i += 3;
            continue;
        }
        if (i + 1 < n) {
            const char d = src[i + 1];
            const bool two = (d == '=' && (c == '=' || c == '!' || c == '<' || c == '>' ||
                                           c == '+' || c == '-' || c == '*' || c == '/' ||
                                           c == '%' || c == '&' || c == '|' || c == '^')) ||
                             (c == '+' && d == '+') || (c == '-' && d == '-');
            if (two) {
                out.push_back({TokKind::Punct, i, i + 2, src.substr(i, 2)});
                i += 2;
                continue;
            }
        }
        out.push_back({TokKind::Punct, i, i + 1, src.substr(i, 1)});
        ++i;
    }
    return out;
}

uint32_t round_up(uint32_t value, uint32_t align) {
    if (align <= 1) return value;
    const uint32_t rem = value % align;
    return rem == 0 ? value : value + (align - rem);
}

bool parse_uint(std::string_view text, uint32_t* out) {
    if (text.empty()) return false;
    uint64_t val = 0;
    for (char c : text) {
        if (c == 'u' || c == 'U') break;
        if (c < '0' || c > '9') return false;
        val = val * 10 + static_cast<uint64_t>(c - '0');
        if (val > 0xFFFFFFFFull) return false;
    }
    *out = static_cast<uint32_t>(val);
    return true;
}

struct TypeLayout {
    uint32_t size140 = 0;
    uint32_t align140 = 0;
    uint32_t size430 = 0;
    uint32_t align430 = 0;
    bool compatible = false;
};

bool is_precision_qualifier(std::string_view w) {
    return w == "highp" || w == "mediump" || w == "lowp";
}

bool is_memory_qualifier(std::string_view w) {
    return w == "readonly" || w == "writeonly" || w == "coherent" ||
           w == "volatile" || w == "restrict";
}

bool is_sampler_type(std::string_view w) {
    return w.rfind("sampler", 0) == 0 || w.rfind("isampler", 0) == 0 ||
           w.rfind("usampler", 0) == 0;
}

bool builtin_layout(std::string_view type, TypeLayout* out) {
    if (type == "float" || type == "int" || type == "uint" || type == "bool") {
        *out = {4, 4, 4, 4, true};
        return true;
    }
    if (type == "vec2" || type == "ivec2" || type == "uvec2" || type == "bvec2") {
        *out = {8, 8, 8, 8, true};
        return true;
    }
    if (type == "vec3" || type == "ivec3" || type == "uvec3" || type == "bvec3") {
        *out = {12, 16, 12, 16, true};
        return true;
    }
    if (type == "vec4" || type == "ivec4" || type == "uvec4" || type == "bvec4") {
        *out = {16, 16, 16, 16, true};
        return true;
    }
    if (type == "mat2" || type == "mat2x2") {
        *out = {32, 16, 16, 8, false};
        return true;
    }
    if (type == "mat2x3" || type == "mat2x4") {
        *out = {32, 16, 32, 16, true};
        return true;
    }
    if (type == "mat3" || type == "mat3x3" || type == "mat3x4") {
        *out = {48, 16, 48, 16, true};
        return true;
    }
    if (type == "mat3x2") {
        *out = {48, 16, 24, 8, false};
        return true;
    }
    if (type == "mat4" || type == "mat4x4" || type == "mat4x3") {
        *out = {64, 16, 64, 16, true};
        return true;
    }
    if (type == "mat4x2") {
        *out = {64, 16, 32, 8, false};
        return true;
    }
    return false;
}

bool lookup_type_layout(std::string_view type,
                        const std::unordered_map<std::string, TypeLayout>& structs,
                        TypeLayout* out) {
    if (builtin_layout(type, out)) return true;
    const auto it = structs.find(std::string(type));
    if (it != structs.end()) {
        *out = it->second;
        return true;
    }
    return false;
}

bool parse_struct_body(const std::vector<Token>& toks, size_t openBrace, size_t closeBrace,
                       const std::unordered_map<std::string, TypeLayout>& structs,
                       TypeLayout* out) {
    uint32_t off140 = 0, off430 = 0;
    uint32_t maxAlign140 = 1, maxAlign430 = 1;
    size_t i = openBrace + 1;
    while (i < closeBrace) {
        while (i < closeBrace && is_precision_qualifier(toks[i].text)) ++i;
        if (i >= closeBrace || toks[i].kind != TokKind::Ident) return false;
        TypeLayout field{};
        if (!lookup_type_layout(toks[i].text, structs, &field) || !field.compatible) return false;
        ++i;
        // Parse one or more declarators separated by ','.
        bool anyDecl = false;
        while (i < closeBrace) {
            if (toks[i].kind != TokKind::Ident) return false;
            ++i;
            anyDecl = true;
            uint32_t fSize140 = field.size140;
            uint32_t fAlign140 = field.align140;
            uint32_t fSize430 = field.size430;
            uint32_t fAlign430 = field.align430;
            if (i < closeBrace && toks[i].text == "[") {
                if (i + 2 >= closeBrace || toks[i + 2].text != "]") return false;
                uint32_t count = 0;
                if (!parse_uint(toks[i + 1].text, &count) || count == 0) return false;
                const uint32_t a140 = std::max<uint32_t>(field.align140, 16);
                const uint32_t s140 = round_up(field.size140, a140);
                const uint32_t a430 = field.align430;
                const uint32_t s430 = round_up(field.size430, a430);
                if (s140 != s430) return false;
                fAlign140 = a140;
                fAlign430 = a430;
                fSize140 = s140 * count;
                fSize430 = s430 * count;
                i += 3;
            }
            off140 = round_up(off140, fAlign140);
            off430 = round_up(off430, fAlign430);
            if (off140 != off430) return false;
            off140 += fSize140;
            off430 += fSize430;
            maxAlign140 = std::max(maxAlign140, fAlign140);
            maxAlign430 = std::max(maxAlign430, fAlign430);
            if (i < closeBrace && toks[i].text == ",") {
                ++i;
                continue;
            }
            break;
        }
        if (!anyDecl || i >= closeBrace || toks[i].text != ";") return false;
        ++i;
    }
    const uint32_t structAlign140 = round_up(maxAlign140, 16);
    const uint32_t structAlign430 = maxAlign430;
    const uint32_t structSize140 = round_up(off140, structAlign140);
    const uint32_t structSize430 = round_up(off430, structAlign430);
    *out = {structSize140, structAlign140, structSize430, structAlign430,
            structSize140 == structSize430 && structSize430 > 0};
    return true;
}

size_t find_matching(const std::vector<Token>& toks, size_t openIdx,
                     std::string_view openTok, std::string_view closeTok) {
    int depth = 0;
    for (size_t i = openIdx; i < toks.size(); ++i) {
        if (toks[i].text == openTok) ++depth;
        else if (toks[i].text == closeTok) {
            if (--depth == 0) return i;
        }
    }
    return toks.size();
}

struct LayoutInfo {
    bool present = false;
    size_t layoutTok = 0;
    size_t closeParenTok = 0;
    bool hasBinding = false;
    unsigned binding = 0;
    bool hasStd430 = false;
    bool hasStd140 = false;
    std::vector<std::string> otherQualifiers;
};

bool parse_layout(const std::vector<Token>& toks, size_t idx, LayoutInfo* out) {
    if (idx + 2 >= toks.size() || toks[idx].text != "layout" || toks[idx + 1].text != "(") {
        return false;
    }
    const size_t close = find_matching(toks, idx + 1, "(", ")");
    if (close >= toks.size()) return false;
    out->present = true;
    out->layoutTok = idx;
    out->closeParenTok = close;
    size_t i = idx + 2;
    while (i < close) {
        const size_t qStart = i;
        while (i < close && toks[i].text != ",") ++i;
        const size_t qEnd = i;
        if (qEnd == qStart) {
            if (i < close) ++i;
            continue;
        }
        if (qEnd - qStart == 3 && toks[qStart].text == "binding" && toks[qStart + 1].text == "=") {
            uint32_t b = 0;
            if (!parse_uint(toks[qStart + 2].text, &b)) return false;
            out->hasBinding = true;
            out->binding = b;
        } else if (qEnd - qStart == 1 && toks[qStart].text == "std430") {
            out->hasStd430 = true;
        } else if (qEnd - qStart == 1 && toks[qStart].text == "std140") {
            out->hasStd140 = true;
        } else {
            std::string q;
            for (size_t k = qStart; k < qEnd; ++k) {
                if (k > qStart) q.push_back(' ');
                q.append(toks[k].text);
            }
            out->otherQualifiers.push_back(std::move(q));
        }
        if (i < close) ++i;
    }
    return true;
}

bool is_write_op(std::string_view op) {
    return op == "=" || op == "+=" || op == "-=" || op == "*=" || op == "/=" ||
           op == "%=" || op == "&=" || op == "|=" || op == "^=" || op == "<<=" ||
           op == ">>=" || op == "++" || op == "--";
}

// Conservative check: returns false if any referenced name is mutated, has .length()
// called on it, or is passed to a function while the shader defines inout/out params.
bool names_are_read_only(const std::vector<Token>& toks, size_t startTok,
                         const std::vector<std::string>& names) {
    // Reject if any function parameter uses inout or out (excluding stage outputs).
    bool hasOutParam = false;
    int braceDepth = 0;
    for (size_t i = 0; i + 1 < toks.size(); ++i) {
        if (toks[i].text == "{") ++braceDepth;
        else if (toks[i].text == "}") --braceDepth;
        if (braceDepth == 0 && toks[i].text == "(") {
            const size_t close = find_matching(toks, i, "(", ")");
            for (size_t k = i + 1; k < close; ++k) {
                if (toks[k].text == "inout" || toks[k].text == "out") {
                    hasOutParam = true;
                    break;
                }
            }
            if (hasOutParam) break;
        }
    }

    for (size_t i = startTok; i < toks.size(); ++i) {
        if (toks[i].kind != TokKind::Ident) continue;
        bool matched = false;
        for (const auto& name : names) {
            if (toks[i].text == name) {
                matched = true;
                break;
            }
        }
        if (!matched) continue;
        // Skip member accesses (foo.name) unless name itself is the root.
        if (i > 0 && toks[i - 1].text == ".") continue;
        if (i > 0 && (toks[i - 1].text == "++" || toks[i - 1].text == "--")) return false;
        size_t j = i + 1;
        while (j < toks.size()) {
            if (toks[j].text == ".") {
                if (j + 2 < toks.size() && toks[j + 1].text == "length" &&
                    toks[j + 2].text == "(") {
                    return false;
                }
                if (j + 1 < toks.size() && toks[j + 1].kind == TokKind::Ident) {
                    j += 2;
                    continue;
                }
                break;
            }
            if (toks[j].text == "[") {
                const size_t close = find_matching(toks, j, "[", "]");
                if (close >= toks.size()) return false;
                j = close + 1;
                continue;
            }
            break;
        }
        if (j < toks.size() && is_write_op(toks[j].text)) return false;
        if (hasOutParam && j < toks.size() &&
            (toks[j].text == "," || toks[j].text == ")")) {
            return false;
        }
    }
    return true;
}

struct TextEdit {
    size_t start = 0;
    size_t end = 0;
    std::string replacement;
};

std::string build_layout_replacement(const LayoutInfo& info, bool forceStd140) {
    std::vector<std::string> parts;
    if (forceStd140 || info.hasStd140) parts.emplace_back("std140");
    for (const auto& q : info.otherQualifiers) parts.push_back(q);
    if (parts.empty()) return {};
    std::string out = "layout(";
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += ", ";
        out += parts[i];
    }
    out += ")";
    return out;
}

}  // namespace

const char* gles31_unsupported_feature(std::string_view source) {
    const std::string clean = strip_glsl_comments(source);
    // "buffer" is reserved in 3.0 GLSL, so any remaining use outside comments is a storage block.
    if (has_word(clean, "buffer")) return "buffer";
    return non_buffer_unsupported_feature_clean(clean);
}

Es31DowngradeResult gles31_downgrade_shader(std::string& source,
                                            std::uint32_t maxUniformBlockBytes) {
    Es31DowngradeResult result;
    size_t versionBegin = 0;
    const size_t versionEnd = version_token_end(source, &versionBegin);
    if (versionEnd == std::string_view::npos) {
        result.status = ShaderDowngrade::NotApplicable;
        return result;
    }
    const std::string clean = strip_glsl_comments(source);
    if (non_buffer_unsupported_feature_clean(clean) != nullptr) {
        result.status = ShaderDowngrade::Unsupported;
        return result;
    }

    const uint32_t uboCapBytes = std::clamp<uint32_t>(maxUniformBlockBytes, 16384u, 65536u);
    const bool hasBuffer = has_word(clean, "buffer");
    const bool hasBinding = has_word(clean, "binding");

    if (!hasBuffer && !hasBinding) {
        source.replace(versionBegin, versionEnd - versionBegin, "#version 300 es");
        result.status = ShaderDowngrade::Downgraded;
        return result;
    }

    const std::vector<Token> toks = tokenize(source);
    std::unordered_map<std::string, TypeLayout> structs;
    std::vector<TextEdit> edits;

    int braceDepth = 0;
    for (size_t i = 0; i < toks.size(); ++i) {
        if (toks[i].text == "{") {
            ++braceDepth;
            continue;
        }
        if (toks[i].text == "}") {
            if (braceDepth > 0) --braceDepth;
            continue;
        }
        if (braceDepth != 0) continue;

        // Collect top-level struct layouts for std430/std140 equivalence checks.
        if (toks[i].text == "struct" && i + 2 < toks.size() &&
            toks[i + 1].kind == TokKind::Ident && toks[i + 2].text == "{") {
            const size_t close = find_matching(toks, i + 2, "{", "}");
            if (close < toks.size()) {
                TypeLayout layout{};
                if (parse_struct_body(toks, i + 2, close, structs, &layout)) {
                    structs[std::string(toks[i + 1].text)] = layout;
                }
                i = close;
                continue;
            }
        }

        // Parse optional layout(...) + qualifiers leading into `buffer` or `uniform`.
        const size_t declStart = i;
        LayoutInfo layout{};
        size_t cur = i;
        if (toks[cur].text == "layout" && parse_layout(toks, cur, &layout)) {
            cur = layout.closeParenTok + 1;
        }

        bool sawWriteOnly = false;
        std::vector<size_t> memQualToks;
        while (cur < toks.size() && is_memory_qualifier(toks[cur].text)) {
            if (toks[cur].text == "writeonly") sawWriteOnly = true;
            memQualToks.push_back(cur);
            ++cur;
        }
        // Memory qualifiers can also appear before layout(...).
        if (!layout.present && !memQualToks.empty() && cur < toks.size() &&
            toks[cur].text == "layout" && parse_layout(toks, cur, &layout)) {
            cur = layout.closeParenTok + 1;
            while (cur < toks.size() && is_memory_qualifier(toks[cur].text)) {
                if (toks[cur].text == "writeonly") sawWriteOnly = true;
                memQualToks.push_back(cur);
                ++cur;
            }
        }

        if (cur >= toks.size()) continue;

        if (toks[cur].text == "buffer") {
            if (sawWriteOnly || !layout.present || (!layout.hasStd430 && !layout.hasStd140)) {
                result.status = ShaderDowngrade::Unsupported;
                return result;
            }
            const size_t bufferTok = cur;
            if (cur + 2 >= toks.size() || toks[cur + 1].kind != TokKind::Ident ||
                toks[cur + 2].text != "{") {
                result.status = ShaderDowngrade::Unsupported;
                return result;
            }
            const std::string blockName(toks[cur + 1].text);
            const size_t openBrace = cur + 2;
            const size_t closeBrace = find_matching(toks, openBrace, "{", "}");
            if (closeBrace >= toks.size()) {
                result.status = ShaderDowngrade::Unsupported;
                return result;
            }

            // Parse block members: fixed-size prefix members plus at most one trailing unsized array.
            uint32_t off140 = 0, off430 = 0;
            bool sawUnsized = false;
            size_t unsizedOpenBracket = 0;
            size_t unsizedCloseBracket = 0;
            uint32_t unsizedStride = 0;
            std::vector<std::string> memberNames;

            size_t m = openBrace + 1;
            while (m < closeBrace) {
                if (sawUnsized) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                while (m < closeBrace && is_precision_qualifier(toks[m].text)) ++m;
                if (m >= closeBrace || toks[m].kind != TokKind::Ident) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                TypeLayout memberType{};
                if (!lookup_type_layout(toks[m].text, structs, &memberType) ||
                    !memberType.compatible) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                ++m;
                if (m >= closeBrace || toks[m].kind != TokKind::Ident) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                memberNames.emplace_back(toks[m].text);
                ++m;

                if (m + 1 < closeBrace && toks[m].text == "[" && toks[m + 1].text == "]") {
                    const uint32_t a140 = std::max<uint32_t>(memberType.align140, 16);
                    const uint32_t s140 = round_up(memberType.size140, a140);
                    const uint32_t a430 = memberType.align430;
                    const uint32_t s430 = round_up(memberType.size430, a430);
                    off140 = round_up(off140, a140);
                    off430 = round_up(off430, a430);
                    if (layout.hasStd430 && (off140 != off430 || s140 != s430)) {
                        result.status = ShaderDowngrade::Unsupported;
                        return result;
                    }
                    sawUnsized = true;
                    unsizedOpenBracket = m;
                    unsizedCloseBracket = m + 1;
                    unsizedStride = s140;
                    m += 2;
                } else if (m + 2 < closeBrace && toks[m].text == "[") {
                    if (toks[m + 2].text != "]") {
                        result.status = ShaderDowngrade::Unsupported;
                        return result;
                    }
                    uint32_t count = 0;
                    if (!parse_uint(toks[m + 1].text, &count) || count == 0) {
                        result.status = ShaderDowngrade::Unsupported;
                        return result;
                    }
                    const uint32_t a140 = std::max<uint32_t>(memberType.align140, 16);
                    const uint32_t s140 = round_up(memberType.size140, a140);
                    const uint32_t a430 = memberType.align430;
                    const uint32_t s430 = round_up(memberType.size430, a430);
                    off140 = round_up(off140, a140);
                    off430 = round_up(off430, a430);
                    if (layout.hasStd430 && (off140 != off430 || s140 != s430)) {
                        result.status = ShaderDowngrade::Unsupported;
                        return result;
                    }
                    off140 += s140 * count;
                    off430 += s430 * count;
                    m += 3;
                } else {
                    off140 = round_up(off140, memberType.align140);
                    off430 = round_up(off430, memberType.align430);
                    if (layout.hasStd430 && off140 != off430) {
                        result.status = ShaderDowngrade::Unsupported;
                        return result;
                    }
                    off140 += memberType.size140;
                    off430 += memberType.size430;
                }
                if (m >= closeBrace || toks[m].text != ";") {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                ++m;
            }

            // Optional instance name before ';'.
            size_t afterClose = closeBrace + 1;
            std::vector<std::string> checkNames;
            if (afterClose < toks.size() && toks[afterClose].kind == TokKind::Ident) {
                checkNames.emplace_back(toks[afterClose].text);
                ++afterClose;
            } else {
                checkNames = memberNames;
            }
            if (afterClose >= toks.size() || toks[afterClose].text != ";") {
                result.status = ShaderDowngrade::Unsupported;
                return result;
            }
            if (checkNames.empty() || !names_are_read_only(toks, afterClose + 1, checkNames)) {
                result.status = ShaderDowngrade::Unsupported;
                return result;
            }

            uint32_t maxElements = 0;
            if (sawUnsized) {
                if (off140 >= uboCapBytes || unsizedStride == 0) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                maxElements = (uboCapBytes - off140) / unsizedStride;
                if (maxElements == 0) {
                    result.status = ShaderDowngrade::Unsupported;
                    return result;
                }
                edits.push_back({toks[unsizedOpenBracket].start,
                                 toks[unsizedCloseBracket].end,
                                 "[" + std::to_string(maxElements) + "]"});
            }

            edits.push_back({toks[layout.layoutTok].start,
                             toks[layout.closeParenTok].end,
                             build_layout_replacement(layout, true)});
            for (size_t qTok : memQualToks) {
                edits.push_back({toks[qTok].start, toks[qTok].end, ""});
            }
            edits.push_back({toks[bufferTok].start, toks[bufferTok].end, "uniform"});

            result.ssboBindings.push_back({blockName, layout.binding, unsizedStride, maxElements});
            i = afterClose;
            continue;
        }

        // Strip ES 3.1 layout(binding = N) on uniform blocks and samplers.
        if (toks[cur].text == "uniform" && layout.present && layout.hasBinding) {
            if (cur + 2 < toks.size() && toks[cur + 1].kind == TokKind::Ident &&
                toks[cur + 2].text == "{") {
                const size_t closeBrace = find_matching(toks, cur + 2, "{", "}");
                if (closeBrace < toks.size()) {
                    edits.push_back({toks[layout.layoutTok].start,
                                     toks[layout.closeParenTok].end,
                                     build_layout_replacement(layout, false)});
                    result.uboBindings.push_back(
                        {std::string(toks[cur + 1].text), layout.binding});
                    i = closeBrace;
                    continue;
                }
            } else {
                size_t t = cur + 1;
                while (t < toks.size() && is_precision_qualifier(toks[t].text)) ++t;
                if (t + 1 < toks.size() && is_sampler_type(toks[t].text) &&
                    toks[t + 1].kind == TokKind::Ident) {
                    edits.push_back({toks[layout.layoutTok].start,
                                     toks[layout.closeParenTok].end,
                                     build_layout_replacement(layout, false)});
                    result.samplerBindings.push_back(
                        {std::string(toks[t + 1].text), layout.binding});
                    i = t + 1;
                    continue;
                }
            }
        }

        // Keep scanning from declStart if nothing matched.
        i = declStart;
    }

    // Apply edits from back to front on a copy so failures leave `source` untouched.
    std::string rewritten = source;
    edits.push_back({versionBegin, versionEnd, "#version 300 es"});
    std::sort(edits.begin(), edits.end(), [](const TextEdit& a, const TextEdit& b) {
        return a.start > b.start;
    });
    for (size_t k = 1; k < edits.size(); ++k) {
        if (edits[k].end > edits[k - 1].start) {
            result.status = ShaderDowngrade::Unsupported;
            result.ssboBindings.clear();
            result.uboBindings.clear();
            result.samplerBindings.clear();
            return result;
        }
    }
    for (const auto& edit : edits) {
        rewritten.replace(edit.start, edit.end - edit.start, edit.replacement);
    }

    if (has_word(rewritten, "buffer")) {
        result.status = ShaderDowngrade::Unsupported;
        result.ssboBindings.clear();
        result.uboBindings.clear();
        result.samplerBindings.clear();
        return result;
    }

    source = std::move(rewritten);
    result.status = ShaderDowngrade::Downgraded;
    return result;
}

ShaderDowngrade gles31_downgrade_shader(std::string& source) {
    return gles31_downgrade_shader(source, 16384u).status;
}

const char* gles31_advertise_version(const char* value, unsigned name) {
    constexpr unsigned kGlVersion = 0x1F02;
    constexpr unsigned kGlslVersion = 0x8B8C;
    if (!value || (name != kGlVersion && name != kGlslVersion)) return value;
    std::string text(value);
    if (name == kGlVersion) {
        constexpr std::string_view from = "OpenGL ES 3.0";
        if (text.compare(0, from.size(), from) != 0) return value;
        if (text.size() > from.size() && is_ident(text[from.size()])) return value;
        text[from.size() - 1] = '1';
    } else {
        constexpr std::string_view from = "OpenGL ES GLSL ES 3.00";
        if (text.compare(0, from.size(), from) != 0) return value;
        if (text.size() > from.size() && is_ident(text[from.size()])) return value;
        text[from.size() - 2] = '1';
    }
    static std::mutex mutex;
    static std::set<std::string> interned;
    std::lock_guard<std::mutex> lock(mutex);
    return interned.insert(std::move(text)).first->c_str();
}

bool gles31_package_listed(std::string_view listText, std::string_view pkg) {
    if (pkg.empty()) return false;
    size_t start = 0;
    while (start <= listText.size()) {
        size_t end = listText.find('\n', start);
        if (end == std::string_view::npos) end = listText.size();
        std::string_view line = listText.substr(start, end - start);
        const size_t hash = line.find('#');
        if (hash != std::string_view::npos) line = line.substr(0, hash);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r'))
            line.remove_prefix(1);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r'))
            line.remove_suffix(1);
        if (line == pkg) return true;
        if (end >= listText.size()) break;
        start = end + 1;
    }
    return false;
}

}  // namespace

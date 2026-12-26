#include "text_layout.hpp"

#include <algorithm>
#include <cstddef>

namespace voyabon::play::detail {

std::uint32_t nextCodepoint(const std::string& text, std::size_t& index) {
    const auto first = static_cast<std::uint8_t>(text[index]);
    if (first < 0x80u) {
        ++index;
        return first;
    }
    int continuationCount = 0;
    std::uint32_t codepoint = 0;
    if ((first & 0xE0u) == 0xC0u) {
        continuationCount = 1;
        codepoint = first & 0x1Fu;
    } else if ((first & 0xF0u) == 0xE0u) {
        continuationCount = 2;
        codepoint = first & 0x0Fu;
    } else if ((first & 0xF8u) == 0xF0u) {
        continuationCount = 3;
        codepoint = first & 0x07u;
    } else {
        ++index;
        return 0xFFFDu;
    }
    if (index + 1 + static_cast<std::size_t>(continuationCount) > text.size()) {
        ++index;
        return 0xFFFDu;
    }
    for (int offset = 1; offset <= continuationCount; ++offset) {
        const auto byte = static_cast<std::uint8_t>(text[index + static_cast<std::size_t>(offset)]);
        if ((byte & 0xC0u) != 0x80u) {
            ++index;
            return 0xFFFDu;
        }
        codepoint = (codepoint << 6U) | (byte & 0x3Fu);
    }
    index += 1 + static_cast<std::size_t>(continuationCount);
    return codepoint;
}

float codepointAdvance(const render2d::BitmapFont& font, std::uint32_t codepoint, float scale) {
    return font.glyph(codepoint).advance * scale;
}

float textWidth(const render2d::BitmapFont& font, const std::string& text, float scale) {
    float width = 0.0f;
    std::uint32_t column = 0;
    for (std::size_t index = 0; index < text.size();) {
        const std::uint32_t codepoint = nextCodepoint(text, index);
        if (codepoint == '\n') {
            column = 0;
            continue;
        }
        if (codepoint == '\r') {
            continue;
        }
        if (codepoint == '\t') {
            const std::uint32_t nextStop = (column / 4U + 1U) * 4U;
            width += static_cast<float>(nextStop - column) * font.glyph(' ').advance * scale;
            column = nextStop;
            continue;
        }
        width += font.glyph(codepoint).advance * scale;
        ++column;
    }
    return width;
}

std::vector<std::string> wrapText(const render2d::BitmapFont& font, const std::string& text,
                                  float scale, float maxWidth) {
    std::vector<std::string> lines;
    if (text.empty()) {
        lines.emplace_back();
        return lines;
    }
    std::size_t paragraphStart = 0;
    while (paragraphStart <= text.size()) {
        const std::size_t newline = text.find('\n', paragraphStart);
        const std::size_t paragraphEnd = newline == std::string::npos ? text.size() : newline;
        std::string paragraph = text.substr(paragraphStart, paragraphEnd - paragraphStart);
        if (!paragraph.empty() && paragraph.back() == '\r') {
            paragraph.pop_back();
        }
        for (char& character : paragraph) {
            if (character == '\t') {
                character = ' ';
            }
        }

        if (maxWidth <= 0.0f || paragraph.empty()) {
            lines.push_back(paragraph);
        } else {
            const std::size_t linesBefore = lines.size();
            std::string current;
            std::size_t lastSpace = std::string::npos;
            std::size_t index = 0;
            while (index < paragraph.size()) {
                const std::size_t start = index;
                const std::uint32_t codepoint = nextCodepoint(paragraph, index);
                const std::string character = paragraph.substr(start, index - start);
                const float advance = codepointAdvance(font, codepoint, scale);
                if (!current.empty() && textWidth(font, current, scale) + advance > maxWidth) {
                    if (lastSpace != std::string::npos && lastSpace > 0) {
                        std::string line = current.substr(0, lastSpace);
                        while (!line.empty() && line.back() == ' ') {
                            line.pop_back();
                        }
                        lines.push_back(line);
                        std::string remainder = current.substr(lastSpace + 1);
                        const std::size_t first = remainder.find_first_not_of(' ');
                        current =
                            first == std::string::npos ? std::string() : remainder.substr(first);
                        lastSpace = current.rfind(' ');
                        if (!current.empty() && codepoint != ' ' &&
                            textWidth(font, current, scale) + advance > maxWidth) {
                            lines.push_back(current);
                            current.clear();
                            lastSpace = std::string::npos;
                        }
                    } else {
                        lines.push_back(current);
                        current.clear();
                        lastSpace = std::string::npos;
                    }
                }
                if (codepoint == ' ' && current.empty()) {
                    continue;
                }
                current += character;
                if (codepoint == ' ') {
                    lastSpace = current.size() - 1;
                }
            }
            if (lines.size() == linesBefore) {
                lines.push_back(current);
            } else if (!current.empty()) {
                lines.push_back(current);
            }
        }

        if (newline == std::string::npos) {
            break;
        }
        paragraphStart = newline + 1;
    }
    return lines;
}

std::string truncateText(const render2d::BitmapFont& font, const std::string& text, float scale,
                         float maxWidth) {
    // Single-line labels: replace ASCII control bytes (including newlines,
    // carriage returns, and tabs) with spaces so project-controlled strings
    // cannot split into extra batcher lines or escape the design box.
    std::string clean = text;
    for (char& character : clean) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x20u || byte == 0x7Fu) {
            character = ' ';
        }
    }
    if (clean.empty() || maxWidth <= 0.0f || textWidth(font, clean, scale) <= maxWidth) {
        return clean;
    }
    std::string result;
    float width = 0.0f;
    for (std::size_t index = 0; index < clean.size();) {
        const std::size_t start = index;
        const std::uint32_t codepoint = nextCodepoint(clean, index);
        const float advance = codepointAdvance(font, codepoint, scale);
        if (!result.empty() && width + advance > maxWidth) {
            break;
        }
        result += clean.substr(start, index - start);
        width += advance;
    }
    return result;
}

}  // namespace voyabon::play::detail

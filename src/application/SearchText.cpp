#include "application/SearchText.h"
#include <algorithm>
#include <cstdint>

namespace campus {
namespace {

bool isAsciiWhitespace(unsigned char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}

bool isFullWidthSpaceAt(std::string_view input, std::size_t pos) {
    return pos + 2 < input.size() && static_cast<unsigned char>(input[pos]) == 0xE3 &&
           static_cast<unsigned char>(input[pos + 1]) == 0x80 &&
           static_cast<unsigned char>(input[pos + 2]) == 0x80;
}

bool isUtf8Continuation(unsigned char byte) {
    return (byte & 0xC0u) == 0x80u;
}

std::size_t utf8CharLength(std::string_view text, std::size_t pos) {
    if (pos >= text.size())
        return 0;
    const auto lead = static_cast<unsigned char>(text[pos]);
    std::size_t len = 1;
    if ((lead & 0x80u) == 0x00u)
        len = 1;
    else if ((lead & 0xE0u) == 0xC0u)
        len = 2;
    else if ((lead & 0xF0u) == 0xE0u)
        len = 3;
    else if ((lead & 0xF8u) == 0xF0u)
        len = 4;
    else
        len = 1;
    if (pos + len > text.size())
        return text.size() - pos;
    for (std::size_t i = 1; i < len; ++i) {
        if (!isUtf8Continuation(static_cast<unsigned char>(text[pos + i])))
            return 1;
    }
    return len;
}

std::vector<std::size_t> utf8CodePointOffsets(std::string_view text) {
    std::vector<std::size_t> offsets;
    offsets.reserve(text.size() / 2 + 1);
    std::size_t pos = 0;
    while (pos < text.size()) {
        offsets.push_back(pos);
        const auto len = utf8CharLength(text, pos);
        pos += len > 0 ? len : 1;
    }
    offsets.push_back(text.size());
    return offsets;
}

} // namespace

std::string foldAscii(std::string_view input) {
    std::string result(input);
    for (auto &ch : result) {
        if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch + ('a' - 'A'));
    }
    return result;
}

std::vector<std::string> tokenizeSearchQuery(std::string_view rawQuery) {
    std::vector<std::string> tokens;
    std::string current;
    const auto flush = [&] {
        if (current.empty())
            return;
        auto folded = foldAscii(current);
        if (std::find(tokens.begin(), tokens.end(), folded) == tokens.end())
            tokens.push_back(std::move(folded));
        current.clear();
    };

    std::size_t i = 0;
    while (i < rawQuery.size()) {
        const auto ch = static_cast<unsigned char>(rawQuery[i]);
        if (isAsciiWhitespace(ch)) {
            flush();
            ++i;
            continue;
        }
        if (isFullWidthSpaceAt(rawQuery, i)) {
            flush();
            i += 3;
            continue;
        }
        current.push_back(rawQuery[i]);
        ++i;
    }
    flush();
    return tokens;
}

std::string normalizeSnippetText(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    bool pendingSpace = false;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto ch = static_cast<unsigned char>(text[i]);
        if (isAsciiWhitespace(ch)) {
            if (!result.empty())
                pendingSpace = true;
            ++i;
            continue;
        }
        if (isFullWidthSpaceAt(text, i)) {
            if (!result.empty())
                pendingSpace = true;
            i += 3;
            continue;
        }
        if (pendingSpace) {
            result.push_back(' ');
            pendingSpace = false;
        }
        const auto len = utf8CharLength(text, i);
        result.append(text.substr(i, len));
        i += len > 0 ? len : 1;
    }
    return result;
}

std::string makeUtf8Snippet(std::string_view text, const std::vector<std::string> &foldedTerms,
                            std::size_t maxCodePoints) {
    const auto normalized = normalizeSnippetText(text);
    if (normalized.empty() || maxCodePoints == 0)
        return {};

    const auto offsets = utf8CodePointOffsets(normalized);
    const std::size_t totalCp = offsets.size() - 1;
    if (totalCp <= maxCodePoints)
        return normalized;

    std::size_t bestBytePos = std::string::npos;
    if (!foldedTerms.empty()) {
        const auto folded = foldAscii(normalized);
        for (const auto &term : foldedTerms) {
            if (term.empty())
                continue;
            const auto pos = folded.find(term);
            if (pos != std::string::npos && (bestBytePos == std::string::npos || pos < bestBytePos))
                bestBytePos = pos;
        }
    }

    std::size_t startCp = 0;
    if (bestBytePos != std::string::npos) {
        const auto it = std::upper_bound(offsets.begin(), offsets.end() - 1, bestBytePos);
        const std::size_t matchCp =
            it == offsets.begin() ? 0 : static_cast<std::size_t>(std::distance(offsets.begin(), it) - 1);
        const std::size_t leadContext = maxCodePoints / 3;
        startCp = matchCp > leadContext ? matchCp - leadContext : 0;
        if (startCp + maxCodePoints > totalCp)
            startCp = totalCp - maxCodePoints;
    }
    const std::size_t endCp = std::min(totalCp, startCp + maxCodePoints);

    std::string snippet;
    if (startCp > 0)
        snippet += "…";
    snippet.append(normalized.data() + offsets[startCp], offsets[endCp] - offsets[startCp]);
    if (endCp < totalCp)
        snippet += "…";
    return snippet;
}

std::string localSearchKindKey(LocalSearchKind kind) {
    switch (kind) {
    case LocalSearchKind::Notice:
        return "notice";
    case LocalSearchKind::Resource:
        return "resource";
    }
    return "notice";
}

std::string localSearchFieldLabel(LocalSearchField field) {
    switch (field) {
    case LocalSearchField::Title:
        return "标题";
    case LocalSearchField::Source:
        return "来源";
    case LocalSearchField::Body:
        return "正文";
    case LocalSearchField::Description:
        return "说明";
    case LocalSearchField::Provider:
        return "提供方";
    case LocalSearchField::AccessNote:
        return "使用说明";
    case LocalSearchField::Tag:
        return "标签";
    }
    return {};
}

} // namespace campus

#pragma once

#include "domain/LocalSearch.h"
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace campus {

// Folds ASCII A-Z to a-z while preserving UTF-8 multibyte bytes verbatim.
std::string foldAscii(std::string_view input);

// Splits a query on ASCII whitespace and full-width space (U+3000).
// Preserves Chinese continuous phrases and literal punctuation; no regex/SQL syntax.
std::vector<std::string> tokenizeSearchQuery(std::string_view rawQuery);

// Collapses whitespace runs (including U+3000) into single ASCII spaces and trims ends.
std::string normalizeSnippetText(std::string_view text);

// Extracts a UTF-8 codepoint-boundary-safe plain-text snippet centered on the first matched term.
std::string makeUtf8Snippet(std::string_view text, const std::vector<std::string> &foldedTerms,
                            std::size_t maxCodePoints = 120);

// Human-readable Chinese labels and stable keys for UI/diagnostics.
std::string localSearchKindKey(LocalSearchKind kind);
std::string localSearchFieldLabel(LocalSearchField field);

} // namespace campus

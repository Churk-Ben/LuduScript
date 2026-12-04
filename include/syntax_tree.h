#pragma once

#include "lexer.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Optional record of the existing recursive-descent parser, before AST reduction.
struct SyntaxNode
{
    std::string rule;
    int line = 1;
    int column = 1;
    std::optional<Token> token;
    std::vector<std::unique_ptr<SyntaxNode>> children;
};

// Check each recorded production against the embedded EBNF grammar.
// Throws on an unknown rule or a production that has drifted from the parser.
void validateSyntaxTree(const SyntaxNode &root);

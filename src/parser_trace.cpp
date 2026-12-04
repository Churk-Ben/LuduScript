#include "parser.h"

Parser::RuleScope::RuleScope(Parser &owner, const char *rule) : parser(owner)
{
    if (!parser.recordSyntax) return;
    auto node = std::make_unique<SyntaxNode>();
    node->rule = rule;
    node->line = parser.cur.line;
    node->column = parser.cur.column;
    auto *current = node.get();
    if (parser.syntaxStack.empty())
        parser.syntaxRoot = std::move(node);
    else
        parser.syntaxStack.back()->children.push_back(std::move(node));
    parser.syntaxStack.push_back(current);
}

Parser::RuleScope::~RuleScope()
{
    if (parser.recordSyntax) parser.syntaxStack.pop_back();
}

void Parser::recordToken(const Token &token)
{
    if (!recordSyntax || syntaxStack.empty()) return;
    auto node = std::make_unique<SyntaxNode>();
    node->line = token.line;
    node->column = token.column;
    node->token = token;
    syntaxStack.back()->children.push_back(std::move(node));
}

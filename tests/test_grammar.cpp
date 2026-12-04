#include "syntax_tree.h"
#include <iostream>
#include <stdexcept>

namespace
{
std::unique_ptr<SyntaxNode> terminal(TokenKind kind, const char *text)
{
    auto node = std::make_unique<SyntaxNode>();
    node->token = Token(kind, text);
    return node;
}

void rejects(const SyntaxNode &node)
{
    try { validateSyntaxTree(node); }
    catch (const std::logic_error &) { return; }
    throw std::runtime_error("Grammar accepted an invalid " + node.rule + " trace");
}
} // namespace

int main()
{
    try
    {
        SyntaxNode program;
        program.rule = "Program";
        rejects(program); // END cannot disappear when parser tracing changes.
        program.children.push_back(terminal(TokenKind::END, ""));
        validateSyntaxTree(program);

        SyntaxNode block;
        block.rule = "Block";
        block.children.push_back(terminal(TokenKind::LBRACE, "{"));
        block.children.push_back(terminal(TokenKind::RBRACE, "}"));
        validateSyntaxTree(block);
        block.children.back() = terminal(TokenKind::RPAREN, ")");
        rejects(block); // A changed delimiter must be reflected in the EBNF.
        block.children.back() = terminal(TokenKind::RBRACE, "}");
        block.children.front() = terminal(TokenKind::STRING, "{");
        rejects(block); // Decoded string values cannot impersonate punctuation.

        SyntaxNode postfix;
        postfix.rule = "Postfix";
        validateSyntaxTree(postfix); // Empty repetition is legal.
        postfix.children.push_back(terminal(TokenKind::LPAREN, "("));
        postfix.children.push_back(terminal(TokenKind::RPAREN, ")"));
        postfix.children.push_back(terminal(TokenKind::DOT, "."));
        postfix.children.push_back(terminal(TokenKind::IDENT, "name"));
        validateSyntaxTree(postfix); // Repeated alternatives and optional args.
        postfix.children.pop_back();
        rejects(postfix);

        SyntaxNode unknown;
        unknown.rule = "NewRuleWithoutGrammar";
        rejects(unknown);
    }
    catch (const std::exception &ex)
    {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}

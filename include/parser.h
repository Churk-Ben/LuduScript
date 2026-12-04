#pragma once

#include "lexer.h"
#include "ast.h"
#include "syntax_tree.h"
#include <memory>
#include <stdexcept>
#include <sstream>

class Parser
{
private:
    Lexer lex;
    Token cur;

    bool recordSyntax;
    std::unique_ptr<SyntaxNode> syntaxRoot;
    std::vector<SyntaxNode *> syntaxStack;
    void recordToken(const Token &token);
    class RuleScope
    {
        Parser &parser;
    public:
        RuleScope(Parser &parser, const char *rule);
        ~RuleScope();
        RuleScope(const RuleScope &) = delete;
        RuleScope &operator=(const RuleScope &) = delete;
    };

    Token peek();
    Token consume();
    bool match(TokenKind k);
    void expect(TokenKind k, const std::string &msg);
    [[noreturn]] void error(const std::string &msg);

    // Expression parsing
    ExprPtr parseExpr();
    ExprPtr parseLogicalOr();
    ExprPtr parseLogicalAnd();
    ExprPtr parseEquality();
    ExprPtr parseComparison();
    ExprPtr parseAddition();
    ExprPtr parseMultiplication();
    ExprPtr parseUnary();
    ExprPtr parsePrimary();
    ExprPtr parseCall(ExprPtr callee);

    // Statement parsing
    StmtPtr parseStmt();
    StmtPtr parseIf();
    StmtPtr parseFor();
    StmtPtr parseObj();
    StmtPtr parseDecl();
    StmtPtr parseDel();
    StmtPtr parseClass();
    StmtPtr parseInput();
    StmtPtr parseOutput();
    std::vector<StmtPtr> parseBlock();

public:
    explicit Parser(std::string src, bool recordSyntax = false);
    std::unique_ptr<Program> parseProgram();
    const SyntaxNode *syntaxTree() const { return syntaxRoot.get(); }
};

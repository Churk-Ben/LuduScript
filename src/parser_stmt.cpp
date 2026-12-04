#include "parser.h"
#include <algorithm>

Parser::Parser(std::string src, bool record) : lex(std::move(src)), recordSyntax(record)
{
    cur = lex.nextToken();
}

Token Parser::peek()
{
    return cur;
}

Token Parser::consume()
{
    Token t = cur;
    recordToken(t);
    cur = lex.nextToken();
    return t;
}

bool Parser::match(TokenKind k)
{
    if (cur.kind == k)
    {
        consume();
        return true;
    }
    return false;
}

void Parser::expect(TokenKind k, const std::string &msg)
{
    if (cur.kind != k)
    {
        error(msg);
    }
    else
        consume();
}

void Parser::error(const std::string &msg)
{
    std::ostringstream oss;
    oss << "Parse error (line " << cur.line << ", column " << cur.column << "): " << msg << " but got '" << cur.text << "'";
    throw std::runtime_error(oss.str());
}

std::unique_ptr<Program> Parser::parseProgram()
{
    RuleScope scope(*this, "Program");
    auto prog = std::make_unique<Program>();
    while (cur.kind != TokenKind::END)
    {
        prog->stmts.push_back(parseStmt());
    }
    recordToken(cur); // END belongs to the complete program.
    return prog;
}

StmtPtr Parser::parseStmt()
{
    RuleScope scope(*this, "Statement");
    if (cur.kind == TokenKind::KW_DEL) return parseDel();
    if (cur.kind == TokenKind::KW_CLASS) return parseClass();
    if (cur.kind == TokenKind::KW_OUTPUT) return parseOutput();
    if (cur.kind == TokenKind::KW_INPUT)
    {
        Lexer lookahead = lex;
        if (lookahead.nextToken().kind == TokenKind::LBRACE)
            return parseInput();
    }
    if (cur.kind == TokenKind::KW_IF)
        return parseIf();
    if (cur.kind == TokenKind::KW_FOR)
        return parseFor();
    if (cur.kind == TokenKind::KW_OBJ)
        return parseObj();
    if (cur.kind == TokenKind::KW_NUM || cur.kind == TokenKind::KW_STR || cur.kind == TokenKind::KW_BOOL || cur.kind == TokenKind::KW_JSON)
        return parseDecl();
    if (cur.kind == TokenKind::KW_BREAK)
    {
        RuleScope branch(*this, "Break");
        int line = cur.line;
        consume();
        auto body = parseBlock();
        return std::make_unique<BreakStmt>(std::move(body), line);
    }
    if (cur.kind == TokenKind::KW_CONTINUE)
    {
        RuleScope branch(*this, "Continue");
        int line = cur.line;
        consume();
        auto body = parseBlock();
        return std::make_unique<ContinueStmt>(std::move(body), line);
    }

    // Check for assignment: IDENT = expr
    if (cur.kind == TokenKind::IDENT)
    {
        // 需要前瞻来判断是否为赋值语句
        // 创建临时词法分析器来检查下一个token
        Lexer tempLex = lex;                   // 复制当前词法分析器状态
        Token tempToken = tempLex.nextToken(); // 获取下一个token

        if (tempToken.kind == TokenKind::ASSIGN)
        {
            RuleScope branch(*this, "Assignment");
            // 这是赋值语句
            int line = cur.line;
            std::string name = cur.text;
            consume(); // consume IDENT
            expect(TokenKind::ASSIGN, "Expected '='");
            auto expr = parseExpr();
            match(TokenKind::SEMI); // Optional semicolon
            return std::make_unique<AssignStmt>(name, std::move(expr), line);
        }
    }

    RuleScope expression(*this, "ExpressionStatement");
    // Expression statement
    auto expr = parseExpr();
    match(TokenKind::SEMI); // Optional semicolon
    int line = expr->line;
    return std::make_unique<ExprStmt>(std::move(expr), line);
}

StmtPtr Parser::parseIf()
{
    RuleScope scope(*this, "If");
    int line = cur.line;
    expect(TokenKind::KW_IF, "Expected 'if'");
    expect(TokenKind::LPAREN, "Expected '(' after 'if'");
    auto cond = parseExpr();
    expect(TokenKind::RPAREN, "Expected ')' after if condition");

    auto ifStmt = std::make_unique<IfStmt>(std::move(cond), line);
    ifStmt->thenBody = parseBlock();

    // Handle elif clauses
    while (cur.kind == TokenKind::KW_ELIF)
    {
        consume(); // consume 'elif'
        expect(TokenKind::LPAREN, "Expected '(' after 'elif'");
        auto elifCond = parseExpr();
        expect(TokenKind::RPAREN, "Expected ')' after elif condition");
        auto elifBody = parseBlock();
        ifStmt->elifs.emplace_back(std::move(elifCond), std::move(elifBody));
    }

    // Handle else clause
    if (cur.kind == TokenKind::KW_ELSE)
    {
        consume(); // consume 'else'
        ifStmt->elseBody = parseBlock();
    }

    return ifStmt;
}

StmtPtr Parser::parseFor()
{
    RuleScope scope(*this, "For");
    int line = cur.line;
    expect(TokenKind::KW_FOR, "Expected 'for'");
    expect(TokenKind::LPAREN, "Expected '(' after 'for'");

    if (cur.kind != TokenKind::IDENT)
        error("Expected iterator variable name");
    std::string iter = cur.text;
    consume();

    expect(TokenKind::COMMA, "Expected ',' after iterator variable");

    auto forStmt = std::make_unique<ForStmt>(iter, line);

    // Parse arguments (1-3 expressions)
    forStmt->args.push_back(parseExpr());
    if (match(TokenKind::COMMA))
    {
        forStmt->args.push_back(parseExpr());
        if (match(TokenKind::COMMA))
        {
            forStmt->args.push_back(parseExpr());
        }
    }

    expect(TokenKind::RPAREN, "Expected ')' after for arguments");
    forStmt->body = parseBlock();

    return forStmt;
}

StmtPtr Parser::parseObj()
{
    RuleScope scope(*this, "Object");
    int line = cur.line;
    expect(TokenKind::KW_OBJ, "Expected 'obj'");
    expect(TokenKind::LPAREN, "Expected '(' after 'obj'");

    if (cur.kind != TokenKind::STRING)
        error("Expected class name string");
    std::string className = cur.text;
    consume();

    expect(TokenKind::COMMA, "Expected ',' after class name");
    auto idExpr = parseExpr();
    expect(TokenKind::RPAREN, "Expected ')' after object id");

    auto objStmt = std::make_unique<ObjStmt>(className, std::move(idExpr), line);
    objStmt->body = parseBlock();

    return objStmt;
}

StmtPtr Parser::parseDecl()
{
    RuleScope scope(*this, "Declaration");
    int line = cur.line;
    std::string type = cur.text;
    consume(); // consume type keyword

    expect(TokenKind::LPAREN, "Expected '(' after type");

    if (cur.kind != TokenKind::IDENT)
        error("Expected variable name");
    std::string name = cur.text;
    consume();

    expect(TokenKind::RPAREN, "Expected ')' after variable name");

    std::optional<ExprPtr> init;
    std::vector<StmtPtr> initBlock;

    if (cur.kind == TokenKind::LBRACE)
    {
        initBlock = parseBlock();
        if (initBlock.size() == 1)
        {
            if (auto expr = dynamic_cast<ExprStmt *>(initBlock.front().get()))
            {
                init = std::move(expr->expr);
                initBlock.clear();
            }
        }
    }

    match(TokenKind::SEMI); // Optional semicolon

    // Use block constructor if we have statements, otherwise use expression constructor
    if (!initBlock.empty())
    {
        return std::make_unique<DeclStmt>(type, name, std::move(initBlock), line);
    }
    else
    {
        return std::make_unique<DeclStmt>(type, name, std::move(init), line);
    }
}

std::vector<StmtPtr> Parser::parseBlock()
{
    RuleScope scope(*this, "Block");
    expect(TokenKind::LBRACE, "Expected '{'");
    std::vector<StmtPtr> stmts;

    while (cur.kind != TokenKind::RBRACE && cur.kind != TokenKind::END)
    {
        stmts.push_back(parseStmt());
    }

    expect(TokenKind::RBRACE, "Expected '}'");
    return stmts;
}

StmtPtr Parser::parseDel()
{
    RuleScope scope(*this, "Delete");
    int line = consume().line;
    bool parens = match(TokenKind::LPAREN);
    if (cur.kind != TokenKind::IDENT) error("Expected variable name after 'del'");
    auto stmt = std::make_unique<DelStmt>(consume().text, line);
    if (parens) expect(TokenKind::RPAREN, "Expected ')' after variable name");
    match(TokenKind::SEMI);
    return stmt;
}

StmtPtr Parser::parseClass()
{
    RuleScope scope(*this, "Class");
    int line = consume().line;
    expect(TokenKind::LPAREN, "Expected '(' after 'class'");
    if (cur.kind != TokenKind::STRING) error("Expected class name string");
    auto stmt = std::make_unique<ClassStmt>(consume().text, line);
    expect(TokenKind::RPAREN, "Expected ')' after class name");
    expect(TokenKind::LBRACE, "Expected '{' before export fields");
    while (cur.kind != TokenKind::RBRACE)
    {
        if (cur.kind != TokenKind::IDENT && cur.kind != TokenKind::STRING)
            error("Expected export field name");
        std::string field = consume().text;
        if (std::find(stmt->fields.begin(), stmt->fields.end(), field) != stmt->fields.end())
            error("Duplicate export field: " + field);
        stmt->fields.push_back(std::move(field));
        if (!match(TokenKind::COMMA)) match(TokenKind::SEMI);
    }
    consume();
    match(TokenKind::SEMI);
    return stmt;
}

StmtPtr Parser::parseInput()
{
    RuleScope scope(*this, "Input");
    auto stmt = std::make_unique<InputStmt>(consume().line);
    stmt->fields = parseBlock();
    std::vector<std::string> names;
    for (const auto &field : stmt->fields)
    {
        auto decl = dynamic_cast<DeclStmt *>(field.get());
        if (!decl) error("Input blocks accept only field declarations");
        if (std::find(names.begin(), names.end(), decl->name) != names.end())
            error("Duplicate input field: " + decl->name);
        names.push_back(decl->name);
    }
    match(TokenKind::SEMI);
    return stmt;
}

StmtPtr Parser::parseOutput()
{
    RuleScope scope(*this, "Output");
    auto stmt = std::make_unique<OutputStmt>(consume().line);
    if (match(TokenKind::LPAREN))
    {
        stmt->expr = parseExpr();
        expect(TokenKind::RPAREN, "Expected ')' after output value");
    }
    else if (cur.kind == TokenKind::LBRACE)
    {
        Lexer lookahead = lex;
        auto first = lookahead.nextToken();
        if (first.kind == TokenKind::STRING || first.kind == TokenKind::RBRACE)
            stmt->expr = parseExpr();
        else
            stmt->body = parseBlock();
    }
    else error("Expected '(' or '{' after 'output'");
    match(TokenKind::SEMI);
    return stmt;
}

#include "parser.h"
#include <unordered_set>

ExprPtr Parser::parseExpr()
{
    RuleScope scope(*this, "Expr");
    return parseLogicalOr();
}

ExprPtr Parser::parseLogicalOr()
{
    RuleScope scope(*this, "LogicalOr");
    auto left = parseLogicalAnd();

    while (cur.kind == TokenKind::OR)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseLogicalAnd();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseLogicalAnd()
{
    RuleScope scope(*this, "LogicalAnd");
    auto left = parseEquality();

    while (cur.kind == TokenKind::AND)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseEquality();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseEquality()
{
    RuleScope scope(*this, "Equality");
    auto left = parseComparison();

    while (cur.kind == TokenKind::EQ || cur.kind == TokenKind::NEQ)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseComparison();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseComparison()
{
    RuleScope scope(*this, "Comparison");
    auto left = parseAddition();

    while (cur.kind == TokenKind::LT || cur.kind == TokenKind::GT ||
           cur.kind == TokenKind::LE || cur.kind == TokenKind::GE)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseAddition();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseAddition()
{
    RuleScope scope(*this, "E");
    auto left = parseMultiplication();

    while (cur.kind == TokenKind::PLUS || cur.kind == TokenKind::MINUS)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseMultiplication();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseMultiplication()
{
    RuleScope scope(*this, "T");
    auto left = parseUnary();

    while (cur.kind == TokenKind::MUL || cur.kind == TokenKind::DIV || cur.kind == TokenKind::MOD)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseUnary();
        left = std::make_unique<BinaryExpr>(std::move(left), op, std::move(right), line);
    }

    return left;
}

ExprPtr Parser::parseUnary()
{
    RuleScope scope(*this, "F");
    if (cur.kind == TokenKind::NOT || cur.kind == TokenKind::MINUS)
    {
        std::string op = cur.text;
        int line = cur.line;
        consume();
        auto right = parseUnary();
        return std::make_unique<UnaryExpr>(op, std::move(right), line);
    }

    return parsePrimary();
}

ExprPtr Parser::parsePrimary()
{
    RuleScope scope(*this, "Primary");
    int line = cur.line;

    if (match(TokenKind::KW_NULL))
        return parseCall(std::make_unique<JsonExpr>(JsonExpr::Kind::NIL, line));
    if (match(TokenKind::LBRACE))
    {
        auto expr = std::make_unique<JsonExpr>(JsonExpr::Kind::OBJECT, line);
        std::unordered_set<std::string> keys;
        if (cur.kind != TokenKind::RBRACE)
        {
            do
            {
                if (cur.kind != TokenKind::STRING) error("Expected quoted JSON object key");
                std::string key = consume().text;
                if (!keys.insert(key).second) error("Duplicate JSON key: " + key);
                expect(TokenKind::COLON, "Expected ':' after JSON key");
                expr->fields.emplace_back(std::move(key), parseExpr());
            } while (match(TokenKind::COMMA));
        }
        expect(TokenKind::RBRACE, "Expected '}' after JSON object");
        return parseCall(std::move(expr));
    }
    if (match(TokenKind::LBRACKET))
    {
        auto expr = std::make_unique<JsonExpr>(JsonExpr::Kind::ARRAY, line);
        if (cur.kind != TokenKind::RBRACKET)
        {
            do { expr->elements.push_back(parseExpr()); } while (match(TokenKind::COMMA));
        }
        expect(TokenKind::RBRACKET, "Expected ']' after JSON array");
        return parseCall(std::move(expr));
    }

    // Numbers (integers and floating point)
    if (cur.kind == TokenKind::NUMBER)
    {
        std::string text = cur.text;
        consume();

        ExprPtr expr;
        // 检查是否包含小数点来判断是整数还是浮点数
        if (text.find_first_of(".eE") != std::string::npos)
        {
            double value = std::stod(text);
            expr = std::make_unique<LiteralExpr>(value, line);
        }
        else
        {
            ll value = std::stoll(text);
            expr = std::make_unique<LiteralExpr>(value, line);
        }

        return parseCall(std::move(expr));
    }

    // Strings
    if (cur.kind == TokenKind::STRING)
    {
        std::string value = cur.text;
        consume();
        auto expr = std::make_unique<LiteralExpr>(value, line);
        return parseCall(std::move(expr));
    }

    // Boolean literals
    if (cur.kind == TokenKind::KW_TRUE)
    {
        consume();
        auto expr = std::make_unique<LiteralExpr>(true, line);
        return parseCall(std::move(expr));
    }

    if (cur.kind == TokenKind::KW_FALSE)
    {
        consume();
        auto expr = std::make_unique<LiteralExpr>(false, line);
        return parseCall(std::move(expr));
    }

    // Identifiers
    if (cur.kind == TokenKind::IDENT || cur.kind == TokenKind::KW_INPUT)
    {
        std::string name = cur.text;
        consume();
        auto expr = std::make_unique<IdentExpr>(name, line);
        return parseCall(std::move(expr));
    }

    // Parenthesized expressions
    if (cur.kind == TokenKind::LPAREN)
    {
        consume(); // consume '('
        auto expr = parseExpr();
        expect(TokenKind::RPAREN, "Expected ')'");
        return parseCall(std::move(expr));
    }

    error("Expected expression");
}

ExprPtr Parser::parseCall(ExprPtr callee)
{
    RuleScope scope(*this, "Postfix");
    while (true)
    {
        if (cur.kind == TokenKind::LPAREN)
        {
            // Function call
            int line = cur.line;
            consume(); // consume '('

            std::vector<ExprPtr> args;
            if (cur.kind != TokenKind::RPAREN)
            {
                args.push_back(parseExpr());
                while (match(TokenKind::COMMA))
                {
                    args.push_back(parseExpr());
                }
            }

            expect(TokenKind::RPAREN, "Expected ')' after arguments");
            callee = std::make_unique<CallExpr>(std::move(callee), std::move(args), line);
        }
        else if (match(TokenKind::LBRACKET))
        {
            int line = cur.line;
            auto index = parseExpr();
            expect(TokenKind::RBRACKET, "Expected ']' after index");
            callee = std::make_unique<IndexExpr>(std::move(callee), std::move(index), line);
        }
        else if (cur.kind == TokenKind::DOT)
        {
            // Member access
            int line = cur.line;
            consume(); // consume '.'

            if (cur.kind != TokenKind::IDENT)
                error("Expected member name after '.'");

            std::string member = cur.text;
            consume();

            callee = std::make_unique<AccessExpr>(std::move(callee), member, line);
        }
        else
        {
            break;
        }
    }

    return callee;
}
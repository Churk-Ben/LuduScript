#include "lexer.h"
#include <cctype>
#include "nlohmann/json.hpp"

Token::Token(TokenKind k, std::string t, int l, int c)
    : kind(k), text(std::move(t)), line(l), column(c) {}

Lexer::Lexer(std::string s) : src(std::move(s)) {}

char Lexer::peek() const
{
    if (i < src.size())
        return src[i];
    return '\0';
}

char Lexer::get()
{
    if (i >= src.size()) return '\0';
    const char c = src[i++];
    if (c == '\n')
    {
        ++line;
        column = 1;
    }
    else if ((static_cast<unsigned char>(c) & 0xc0) != 0x80)
    {
        // UTF-8 continuation bytes do not start another source character.
        ++column;
    }
    return c;
}

void Lexer::skipWhitespace()
{
    while (true)
    {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r')
        {
            get();
        }
        else if (c == '\n')
        {
            get();
        }
        else if (c == '/' && i + 1 < src.size() && src[i + 1] == '/')
        {
            // 跳过注释
            while (peek() != '\n' && peek() != '\0')
                get();
        }
        else
        {
            break;
        }
    }
}

Token Lexer::nextToken()
{
    skipWhitespace();
    const int startLine = line;
    const int startColumn = column;
    const auto token = [startLine, startColumn](TokenKind kind, std::string text) {
        return Token(kind, std::move(text), startLine, startColumn);
    };
    char c = peek();
    // 结束Token
    if (c == '\0')
        return token(TokenKind::END, "");

    if (c == ':') { get(); return token(TokenKind::COLON, ":"); }
    if (c == '[') { get(); return token(TokenKind::LBRACKET, "["); }
    if (c == ']') { get(); return token(TokenKind::RBRACKET, "]"); }

    // 单字符Token
    if (c == '(')
    {
        get();
        return token(TokenKind::LPAREN, "(");
    }
    if (c == ')')
    {
        get();
        return token(TokenKind::RPAREN, ")");
    }
    if (c == '{')
    {
        get();
        return token(TokenKind::LBRACE, "{");
    }
    if (c == '}')
    {
        get();
        return token(TokenKind::RBRACE, "}");
    }
    if (c == ',')
    {
        get();
        return token(TokenKind::COMMA, ",");
    }
    if (c == ';')
    {
        get();
        return token(TokenKind::SEMI, ";");
    }
    if (c == '.')
    {
        get();
        return token(TokenKind::DOT, ".");
    }
    if (c == '+')
    {
        get();
        return token(TokenKind::PLUS, "+");
    }
    if (c == '-')
    {
        get();
        return token(TokenKind::MINUS, "-");
    }
    if (c == '*')
    {
        get();
        return token(TokenKind::MUL, "*");
    }
    if (c == '/')
    {
        get();
        return token(TokenKind::DIV, "/");
    }
    if (c == '%')
    {
        get();
        return token(TokenKind::MOD, "%");
    }

    // 双字符Token
    if (c == '=')
    {
        get();
        if (peek() == '=')
        {
            get();
            return token(TokenKind::EQ, "==");
        }
        return token(TokenKind::ASSIGN, "="); // TODO 这里有赋值符号的token
    }
    if (c == '!')
    {
        get();
        if (peek() == '=')
        {
            get();
            return token(TokenKind::NEQ, "!=");
        }
        return token(TokenKind::NOT, "!");
    }
    if (c == '<')
    {
        get();
        if (peek() == '=')
        {
            get();
            return token(TokenKind::LE, "<=");
        }
        return token(TokenKind::LT, "<");
    }
    if (c == '>')
    {
        get();
        if (peek() == '=')
        {
            get();
            return token(TokenKind::GE, ">=");
        }
        return token(TokenKind::GT, ">");
    }
    if (c == '&' && i + 1 < src.size() && src[i + 1] == '&')
    {
        get();
        get();
        return token(TokenKind::AND, "&&");
    }
    if (c == '|' && i + 1 < src.size() && src[i + 1] == '|')
    {
        get();
        get();
        return token(TokenKind::OR, "||");
    }

    // 标识符或保留字
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
    {
        std::string s;
        while (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')
            s.push_back(get());

        // 检查保留字
        if (s == "if")
            return token(TokenKind::KW_IF, s);
        if (s == "elif")
            return token(TokenKind::KW_ELIF, s);
        if (s == "else")
            return token(TokenKind::KW_ELSE, s);
        if (s == "for")
            return token(TokenKind::KW_FOR, s);
        if (s == "obj")
            return token(TokenKind::KW_OBJ, s);
        if (s == "num")
            return token(TokenKind::KW_NUM, s);
        if (s == "str")
            return token(TokenKind::KW_STR, s);
        if (s == "bool")
            return token(TokenKind::KW_BOOL, s);
        if (s == "break")
            return token(TokenKind::KW_BREAK, s);
        if (s == "continue")
            return token(TokenKind::KW_CONTINUE, s);
        if (s == "true")
            return token(TokenKind::KW_TRUE, s);
        if (s == "false")
            return token(TokenKind::KW_FALSE, s);

        if (s == "del")
            return token(TokenKind::KW_DEL, s);
        if (s == "class")
            return token(TokenKind::KW_CLASS, s);
        if (s == "input")
            return token(TokenKind::KW_INPUT, s);
        if (s == "output")
            return token(TokenKind::KW_OUTPUT, s);
        if (s == "json")
            return token(TokenKind::KW_JSON, s);
        if (s == "null")
            return token(TokenKind::KW_NULL, s);

        return token(TokenKind::IDENT, s);
    }

    // Numbers
    if (std::isdigit(static_cast<unsigned char>(c)))
    {
        std::string s;
        while (std::isdigit(static_cast<unsigned char>(peek())))
            s.push_back(get());

        // Only consume a decimal point when it is followed by a digit.
        if (peek() == '.' && i + 1 < src.size() &&
            std::isdigit(static_cast<unsigned char>(src[i + 1])))
        {
            s.push_back(get());
            while (std::isdigit(static_cast<unsigned char>(peek())))
                s.push_back(get());
        }

        if (peek() == 'e' || peek() == 'E')
        {
            s.push_back(get());
            if (peek() == '+' || peek() == '-') s.push_back(get());
            if (!std::isdigit(static_cast<unsigned char>(peek()))) return token(TokenKind::UNKNOWN, s);
            while (std::isdigit(static_cast<unsigned char>(peek()))) s.push_back(get());
        }
        return token(TokenKind::NUMBER, s);
    }

    // Decode strings with the same escaping and Unicode rules as external JSON.
    if (c == '"')
    {
        std::string raw(1, get());
        bool escaped = false;
        while (peek() != '\0')
        {
            char ch = get();
            raw.push_back(ch);
            if (ch == '"' && !escaped)
            {
                try
                {
                    return token(TokenKind::STRING, nlohmann::json::parse(raw).get<std::string>());
                }
                catch (const nlohmann::json::exception &)
                {
                    return token(TokenKind::UNKNOWN, raw);
                }
            }
            if (ch == '\\' && !escaped) escaped = true;
            else escaped = false;
        }
        return token(TokenKind::UNKNOWN, raw);
    }

    // 未知Token
    get();
    return token(TokenKind::UNKNOWN, std::string(1, c));
}

const char *tokenName(TokenKind kind)
{
    switch (kind)
    {
#define TOKEN_NAME(name) case TokenKind::name: return #name;
        TOKEN_NAME(END)
        TOKEN_NAME(IDENT)
        TOKEN_NAME(NUMBER)
        TOKEN_NAME(STRING)
        TOKEN_NAME(BOOL)
        TOKEN_NAME(KW_IF)
        TOKEN_NAME(KW_ELIF)
        TOKEN_NAME(KW_ELSE)
        TOKEN_NAME(KW_FOR)
        TOKEN_NAME(KW_BREAK)
        TOKEN_NAME(KW_CONTINUE)
        TOKEN_NAME(KW_OBJ)
        TOKEN_NAME(KW_NUM)
        TOKEN_NAME(KW_STR)
        TOKEN_NAME(KW_BOOL)
        TOKEN_NAME(KW_TRUE)
        TOKEN_NAME(KW_FALSE)
        TOKEN_NAME(KW_DEL)
        TOKEN_NAME(KW_CLASS)
        TOKEN_NAME(KW_INPUT)
        TOKEN_NAME(KW_OUTPUT)
        TOKEN_NAME(KW_JSON)
        TOKEN_NAME(KW_NULL)
        TOKEN_NAME(LPAREN)
        TOKEN_NAME(RPAREN)
        TOKEN_NAME(LBRACE)
        TOKEN_NAME(RBRACE)
        TOKEN_NAME(COMMA)
        TOKEN_NAME(SEMI)
        TOKEN_NAME(DOT)
        TOKEN_NAME(COLON)
        TOKEN_NAME(LBRACKET)
        TOKEN_NAME(RBRACKET)
        TOKEN_NAME(PLUS)
        TOKEN_NAME(MINUS)
        TOKEN_NAME(MUL)
        TOKEN_NAME(DIV)
        TOKEN_NAME(MOD)
        TOKEN_NAME(EQ)
        TOKEN_NAME(ASSIGN)
        TOKEN_NAME(NEQ)
        TOKEN_NAME(LT)
        TOKEN_NAME(GT)
        TOKEN_NAME(LE)
        TOKEN_NAME(GE)
        TOKEN_NAME(AND)
        TOKEN_NAME(OR)
        TOKEN_NAME(NOT)
        TOKEN_NAME(UNKNOWN)
#undef TOKEN_NAME
    }
    throw std::logic_error("Unhandled token kind in debug output");
}

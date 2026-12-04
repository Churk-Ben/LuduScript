#include "syntax_tree.h"
#include "grammar_source.h"
#include "nlohmann/json.hpp"
#include <cctype>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace
{
struct Pattern
{
    enum Kind { SYMBOL, LITERAL, SEQUENCE, CHOICE, OPTIONAL, REPEAT } kind;
    std::string text;
    std::vector<Pattern> children;
};

// EBNF describes the children of each recorded recursive-descent rule.
// Nonterminals match child rule names, rather than invoking a second parser.
class Grammar
{
    std::string_view source = luduscriptGrammar;
    size_t cursor = 0;
    enum Kind { END, NAME, QUOTED, PUNCT } kind = END;
    std::string word;
    std::map<std::string, Pattern> rules;

    [[noreturn]] void error(const std::string &message) const
    {
        throw std::logic_error("Invalid embedded grammar: " + message);
    }

    void next()
    {
        while (cursor < source.size())
        {
            if (std::isspace(static_cast<unsigned char>(source[cursor]))) ++cursor;
            else if (source[cursor] == '#')
                while (cursor < source.size() && source[cursor] != '\n') ++cursor;
            else break;
        }
        word.clear();
        if (cursor == source.size()) { kind = END; return; }
        char c = source[cursor++];
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
        {
            kind = NAME;
            word += c;
            while (cursor < source.size() &&
                   (std::isalnum(static_cast<unsigned char>(source[cursor])) || source[cursor] == '_'))
                word += source[cursor++];
        }
        else if (c == '"')
        {
            kind = QUOTED;
            const size_t start = cursor - 1;
            bool escaped = false;
            while (cursor < source.size())
            {
                c = source[cursor++];
                if (c == '"' && !escaped)
                {
                    word = nlohmann::json::parse(std::string(source.substr(start, cursor - start))).get<std::string>();
                    return;
                }
                if (c == '\\' && !escaped) escaped = true;
                else escaped = false;
            }
            error("unterminated literal");
        }
        else
        {
            kind = PUNCT;
            word += c;
        }
    }

    bool at(const char *value) const { return kind == PUNCT && word == value; }

    void expect(const char *value)
    {
        if (!at(value)) error(std::string("expected '") + value + "', got '" + word + "'");
        next();
    }

    Pattern choice()
    {
        Pattern result{Pattern::CHOICE, {}, {sequence()}};
        while (at("|")) { next(); result.children.push_back(sequence()); }
        return result;
    }

    Pattern sequence()
    {
        Pattern result{Pattern::SEQUENCE, {}, {}};
        while (kind == NAME || kind == QUOTED || at("(") || at("[") || at("{"))
        {
            if (kind == NAME || kind == QUOTED)
            {
                result.children.push_back({kind == NAME ? Pattern::SYMBOL : Pattern::LITERAL, word, {}});
                next();
            }
            else
            {
                const std::string open = word;
                next();
                Pattern inner = choice();
                expect(open == "(" ? ")" : open == "[" ? "]" : "}");
                if (open == "(") result.children.push_back(std::move(inner));
                else result.children.push_back({open == "[" ? Pattern::OPTIONAL : Pattern::REPEAT,
                                                {}, {std::move(inner)}});
            }
        }
        return result;
    }

    void checkReferences(const Pattern &pattern) const
    {
        if (pattern.kind == Pattern::SYMBOL && !rules.count(pattern.text))
        {
            bool terminal = false;
            for (int k = 0; k <= static_cast<int>(TokenKind::UNKNOWN); ++k)
                if (pattern.text == tokenName(static_cast<TokenKind>(k))) terminal = true;
            if (!terminal) error("undefined symbol " + pattern.text);
        }
        for (const auto &child : pattern.children) checkReferences(child);
    }

    using Positions = std::set<size_t>;
    using Children = std::vector<std::unique_ptr<SyntaxNode>>;

    Positions match(const Pattern &pattern, const Children &children, size_t start) const
    {
        if (pattern.kind == Pattern::SYMBOL || pattern.kind == Pattern::LITERAL)
        {
            if (start == children.size()) return {};
            const auto &node = *children[start];
            bool found;
            if (pattern.kind == Pattern::LITERAL)
            {
                // STRING text is decoded by the lexer: "{" must not match the
                // grammar's opening-brace terminal just because its value is {.
                found = node.token && node.token->kind != TokenKind::STRING &&
                        node.token->text == pattern.text;
            }
            else
                found = node.token ? pattern.text == tokenName(node.token->kind) : pattern.text == node.rule;
            return found ? Positions{start + 1} : Positions{};
        }
        if (pattern.kind == Pattern::SEQUENCE)
        {
            Positions positions{start};
            for (const auto &part : pattern.children)
            {
                Positions nextPositions;
                for (auto pos : positions)
                {
                    auto ends = match(part, children, pos);
                    nextPositions.insert(ends.begin(), ends.end());
                }
                positions = std::move(nextPositions);
                if (positions.empty()) break;
            }
            return positions;
        }
        if (pattern.kind == Pattern::CHOICE)
        {
            Positions positions;
            for (const auto &part : pattern.children)
            {
                auto ends = match(part, children, start);
                positions.insert(ends.begin(), ends.end());
            }
            return positions;
        }
        Positions positions{start};
        auto ends = match(pattern.children.front(), children, start);
        positions.insert(ends.begin(), ends.end());
        if (pattern.kind == Pattern::OPTIONAL) return positions;
        // Each endpoint is visited once, including nullable repetitions.
        std::vector<size_t> pending(ends.begin(), ends.end());
        for (size_t i = 0; i < pending.size(); ++i)
        {
            ends = match(pattern.children.front(), children, pending[i]);
            for (auto pos : ends)
                if (positions.insert(pos).second) pending.push_back(pos);
        }
        return positions;
    }

public:
    Grammar()
    {
        next();
        while (kind != END)
        {
            if (kind != NAME) error("expected rule name");
            std::string name = word;
            next();
            expect("=");
            auto body = choice();
            expect(";");
            if (!rules.emplace(name, std::move(body)).second) error("duplicate rule " + name);
        }
        if (!rules.count("Program")) error("missing Program rule");
        for (const auto &rule : rules) checkReferences(rule.second);
    }

    void validate(const SyntaxNode &node) const
    {
        if (node.token) return;
        auto rule = rules.find(node.rule);
        if (rule == rules.end()) error("missing rule " + node.rule);
        if (!match(rule->second, node.children, 0).count(node.children.size()))
            throw std::logic_error("Grammar mismatch in " + node.rule + " (line " +
                std::to_string(node.line) + ", column " + std::to_string(node.column) + ")");
        for (const auto &child : node.children) validate(*child);
    }
};
} // namespace

void validateSyntaxTree(const SyntaxNode &root)
{
    static const Grammar grammar;
    grammar.validate(root);
}

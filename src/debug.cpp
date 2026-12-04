#include "debug.h"
#include "parser.h"
#include "nlohmann/json.hpp"
#include <ostream>

namespace
{
using Json = nlohmann::json;

Json dumpNode(const Node *node);

template <typename T>
Json dumpNodes(const std::vector<std::unique_ptr<T>> &nodes)
{
    Json result = Json::array();
    for (const auto &node : nodes) result.push_back(dumpNode(node.get()));
    return result;
}

Json dumpNode(const Node *node)
{
    if (!node) return nullptr;
    Json result = {{"node", ""}, {"line", node->line}};
    if (auto n = dynamic_cast<const Program *>(node))
    {
        result["node"] = "Program";
        result["stmts"] = dumpNodes(n->stmts);
    }
    else if (auto n = dynamic_cast<const LiteralExpr *>(node))
    {
        result["node"] = "LiteralExpr";
        switch (n->kind)
        {
        case LiteralExpr::Kind::INTEGER:
            result["kind"] = "INTEGER"; result["value"] = n->ival; break;
        case LiteralExpr::Kind::FLOAT:
            result["kind"] = "FLOAT"; result["value"] = n->dval; break;
        case LiteralExpr::Kind::STRING:
            result["kind"] = "STRING"; result["value"] = n->sval; break;
        case LiteralExpr::Kind::BOOL:
            result["kind"] = "BOOL"; result["value"] = n->bval; break;
        }
    }
    else if (auto n = dynamic_cast<const IdentExpr *>(node))
    {
        result["node"] = "IdentExpr";
        result["name"] = n->name;
    }
    else if (auto n = dynamic_cast<const UnaryExpr *>(node))
    {
        result["node"] = "UnaryExpr";
        result["op"] = n->op;
        result["rhs"] = dumpNode(n->rhs.get());
    }
    else if (auto n = dynamic_cast<const BinaryExpr *>(node))
    {
        result["node"] = "BinaryExpr";
        result["op"] = n->op;
        result["lhs"] = dumpNode(n->lhs.get());
        result["rhs"] = dumpNode(n->rhs.get());
    }
    else if (auto n = dynamic_cast<const CallExpr *>(node))
    {
        result["node"] = "CallExpr";
        result["callee"] = dumpNode(n->callee.get());
        result["args"] = dumpNodes(n->args);
    }
    else if (auto n = dynamic_cast<const AccessExpr *>(node))
    {
        result["node"] = "AccessExpr";
        result["target"] = dumpNode(n->target.get());
        result["member"] = n->member;
    }
    else if (auto n = dynamic_cast<const IndexExpr *>(node))
    {
        result["node"] = "IndexExpr";
        result["target"] = dumpNode(n->target.get());
        result["index"] = dumpNode(n->index.get());
    }
    else if (auto n = dynamic_cast<const JsonExpr *>(node))
    {
        result["node"] = "JsonExpr";
        switch (n->kind)
        {
        case JsonExpr::Kind::OBJECT:
            result["kind"] = "OBJECT";
            result["fields"] = Json::array();
            for (const auto &field : n->fields)
                result["fields"].push_back({{"name", field.first}, {"value", dumpNode(field.second.get())}});
            break;
        case JsonExpr::Kind::ARRAY:
            result["kind"] = "ARRAY";
            result["elements"] = dumpNodes(n->elements);
            break;
        case JsonExpr::Kind::NIL:
            result["kind"] = "NIL";
            break;
        }
    }
    else if (auto n = dynamic_cast<const ExprStmt *>(node))
    {
        result["node"] = "ExprStmt";
        result["expr"] = dumpNode(n->expr.get());
    }
    else if (auto n = dynamic_cast<const AssignStmt *>(node))
    {
        result["node"] = "AssignStmt";
        result["name"] = n->name;
        result["expr"] = dumpNode(n->expr.get());
    }
    else if (auto n = dynamic_cast<const DeclStmt *>(node))
    {
        result["node"] = "DeclStmt";
        result["type"] = n->type;
        result["name"] = n->name;
        result["init"] = n->init ? dumpNode(n->init->get()) : Json(nullptr);
        result["initBlock"] = dumpNodes(n->initBlock);
    }
    else if (auto n = dynamic_cast<const IfStmt *>(node))
    {
        result["node"] = "IfStmt";
        result["cond"] = dumpNode(n->cond.get());
        result["thenBody"] = dumpNodes(n->thenBody);
        result["elifs"] = Json::array();
        for (const auto &branch : n->elifs)
            result["elifs"].push_back({{"cond", dumpNode(branch.first.get())}, {"body", dumpNodes(branch.second)}});
        result["elseBody"] = dumpNodes(n->elseBody);
    }
    else if (auto n = dynamic_cast<const ForStmt *>(node))
    {
        result["node"] = "ForStmt";
        result["iter"] = n->iter;
        result["args"] = dumpNodes(n->args);
        result["body"] = dumpNodes(n->body);
    }
    else if (auto n = dynamic_cast<const ObjStmt *>(node))
    {
        result["node"] = "ObjStmt";
        result["className"] = n->className;
        result["idExpr"] = dumpNode(n->idExpr.get());
        result["body"] = dumpNodes(n->body);
    }
    else if (auto n = dynamic_cast<const BreakStmt *>(node))
    {
        result["node"] = "BreakStmt";
        result["body"] = dumpNodes(n->body);
    }
    else if (auto n = dynamic_cast<const ContinueStmt *>(node))
    {
        result["node"] = "ContinueStmt";
        result["body"] = dumpNodes(n->body);
    }
    else if (auto n = dynamic_cast<const DelStmt *>(node))
    {
        result["node"] = "DelStmt";
        result["name"] = n->name;
    }
    else if (auto n = dynamic_cast<const ClassStmt *>(node))
    {
        result["node"] = "ClassStmt";
        result["name"] = n->name;
        result["fields"] = n->fields;
    }
    else if (auto n = dynamic_cast<const InputStmt *>(node))
    {
        result["node"] = "InputStmt";
        result["fields"] = dumpNodes(n->fields);
    }
    else if (auto n = dynamic_cast<const OutputStmt *>(node))
    {
        result["node"] = "OutputStmt";
        result["expr"] = dumpNode(n->expr.get());
        result["body"] = dumpNodes(n->body);
    }
    else
        throw std::logic_error("Unhandled AST node in debug output");
    return result;
}

void visibleSyntax(const SyntaxNode &node, std::vector<const SyntaxNode *> &result)
{
    if (node.rule == "Postfix" && node.children.empty()) return;
    // Omit pass-through precedence levels, while retaining the teaching E/T/F
    // hierarchy. Validation always uses the complete, unabridged trace.
    if (node.rule == "Statement" || node.rule == "Expr" || node.rule == "LogicalOr" ||
        node.rule == "LogicalAnd" || node.rule == "Equality" || node.rule == "Comparison" ||
        node.rule == "Primary" || node.rule == "Postfix")
    {
        std::vector<const SyntaxNode *> children;
        for (const auto &child : node.children) visibleSyntax(*child, children);
        if (children.size() == 1)
        {
            result.push_back(children.front());
            return;
        }
    }
    result.push_back(&node);
}

void dumpSyntax(const SyntaxNode &node, std::ostream &out,
                const std::string &prefix = "", bool last = true, bool root = true)
{
    if (!root) out << prefix << (last ? "└── " : "├── ");
    if (node.token)
        out << tokenName(node.token->kind) << ' ' << Json(node.token->text).dump();
    else
        out << node.rule;
    out << " [" << node.line << ':' << node.column << "]\n";

    std::vector<const SyntaxNode *> children;
    for (const auto &child : node.children) visibleSyntax(*child, children);
    const std::string nextPrefix = root ? "" : prefix + (last ? "    " : "│   ");
    for (size_t i = 0; i < children.size(); ++i)
        dumpSyntax(*children[i], out, nextPrefix, i + 1 == children.size(), false);
}
} // namespace

bool dumpDebug(const std::string &source, const std::string &mode, std::ostream &out)
{
    if (mode != "lexer" && mode != "ast" && mode != "parser" && mode != "all")
        throw std::invalid_argument("Unknown debug mode: " + mode);

    if (mode == "lexer" || mode == "all")
    {
        out << "=== Lexer ===\nline\tcolumn\tkind\ttext\n";
        Lexer lexer(source);
        bool valid = true;
        while (true)
        {
            const auto token = lexer.nextToken();
            // JSON quoting keeps control characters on one line. Replace invalid
            // UTF-8 bytes so even malformed source can still be inspected.
            out << token.line << '\t' << token.column << '\t' << tokenName(token.kind) << '\t'
                << Json(token.text).dump(-1, ' ', false, Json::error_handler_t::replace) << '\n';
            if (token.kind == TokenKind::UNKNOWN) valid = false;
            if (token.kind == TokenKind::END) break;
        }
        if (!valid) return false;
    }
    if (mode == "ast" || mode == "parser" || mode == "all")
    {
        const bool showParser = mode == "parser" || mode == "all";
        Parser parser(source, showParser);
        const auto program = parser.parseProgram();
        if (showParser)
        {
            validateSyntaxTree(*parser.syntaxTree());
            out << "=== Parser ===\n";
            dumpSyntax(*parser.syntaxTree(), out);
        }
        if (mode == "ast" || mode == "all")
            out << "=== AST ===\n" << dumpNode(program.get()).dump(2) << '\n';
    }
    return true;
}

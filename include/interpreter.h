#pragma once

#include "ast.h"
#include "nlohmann/json.hpp"
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <vector>

using json = nlohmann::json;

// Loop control exceptions
struct BreakException : std::exception
{
};
struct ContinueException : std::exception
{
};

// Value type for runtime values
struct Value
{
    enum class Type
    {
        NUM,
        STR,
        BOOL,
        JSON
    } type = Type::JSON;

    double nval = 0; // Numeric value used by arithmetic
    bool isInteger = false;
    std::string sval;
    bool bval = false;
    json jval = nullptr; // Also preserves exact JSON numbers during input/output

    static Value makeInt(ll i);
    static Value makeNum(double n);
    static Value makeStr(std::string s);
    static Value makeBool(bool b);
    static Value fromJson(const json &value);
    json toJson() const;

    std::string toStr() const;
    double toNum() const;
    ll toInt() const;
    bool toBool() const;
    bool isInt() const; // Check if this numeric value should be treated as integer
};

// Runtime environment
struct Env
{
    // Variable stack
    std::vector<std::unordered_map<std::string, Value>> stack;
    std::vector<std::unordered_set<std::string>> deleted;
    // Current object being built (if any)
    std::optional<json> current_object;
    // Set of declared object fields
    std::unordered_set<std::string> declared_fields;
    std::unordered_set<std::string> deleted_fields;
    size_t object_scope = 0;
    bool object_metadata = false;
    std::unordered_map<std::string, std::vector<std::string>> classes;
    json input = json::object();
    // Output array
    json output = json::array();

    void pushScope();
    void popScope();
    void setVar(const std::string &k, const Value &v);
    std::optional<Value> getVar(const std::string &k);
    void assignVar(const std::string &k, const Value &v);
    void deleteVar(const std::string &k);
    bool wasDeleted(const std::string &k) const;
};

// Interpreter class
class Interpreter
{
private:
    Env env;

    // Expression evaluation
    Value evalExpr(Expr *e);
    Value evalLiteral(LiteralExpr *lit);
    Value evalIdent(IdentExpr *id);
    Value evalUnary(UnaryExpr *u);
    Value evalBinary(BinaryExpr *b);
    Value evalCall(CallExpr *c);
    Value evalAccess(AccessExpr *a);

    // Statement execution
    void execStmt(Stmt *s);
    void execBlock(const std::vector<StmtPtr> &body);
    Value evalDecl(DeclStmt *decl);
    json buildObject(const std::vector<StmtPtr> &body, json object, bool metadata = false);

    // Helper functions for return values
    Value execIfWithReturn(IfStmt *is);
    Value execBlockWithReturn(const std::vector<StmtPtr> &body);

public:
    explicit Interpreter(json input = json::object());

    void execute(Program *program);
    std::string getOutput(bool pretty = false) const;
};

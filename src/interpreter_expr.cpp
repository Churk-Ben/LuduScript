#include "interpreter.h"
#include <stdexcept>
#include <algorithm>
#include <cmath>

// Value implementation
Value Value::makeInt(ll i)
{
    Value v;
    v.type = Type::NUM;
    v.nval = static_cast<double>(i);
    v.isInteger = true;
    v.jval = i;
    return v;
}

Value Value::makeNum(double n)
{
    Value v;
    v.type = Type::NUM;
    v.nval = n;
    v.isInteger = false;
    v.jval = n;
    return v;
}

Value Value::makeStr(std::string s)
{
    Value x;
    x.type = Type::STR;
    x.sval = std::move(s);
    return x;
}

Value Value::makeBool(bool b)
{
    Value x;
    x.type = Type::BOOL;
    x.bval = b;
    return x;
}

Value Value::fromJson(const json &value)
{
    if (value.is_string()) return makeStr(value.get<std::string>());
    if (value.is_boolean()) return makeBool(value.get<bool>());
    Value result;
    result.jval = value;
    if (value.is_number())
    {
        result.type = Type::NUM;
        result.nval = value.get<double>();
        result.isInteger = value.is_number_integer();
    }
    return result;
}

json Value::toJson() const
{
    if (type == Type::STR) return sval;
    if (type == Type::BOOL) return bval;
    return jval;
}

std::string Value::toStr() const
{
    if (type == Type::STR)
        return sval;
    if (type == Type::NUM)
    {
        if (isInteger)
            return jval.dump();
        else
            return std::to_string(nval);
    }
    if (type == Type::BOOL)
        return bval ? "true" : "false";
    return jval.dump();
}

double Value::toNum() const
{
    if (type == Type::NUM)
        return nval;
    if (type == Type::STR)
    {
        try
        {
            return std::stod(sval);
        }
        catch (...)
        {
            return 0.0;
        }
    }
    if (type == Type::BOOL)
        return bval ? 1.0 : 0.0;
    throw std::runtime_error("Cannot convert JSON object, array or null to number");
}

ll Value::toInt() const
{
    if (type == Type::NUM)
        return static_cast<ll>(nval);
    if (type == Type::STR)
    {
        try
        {
            return std::stoll(sval);
        }
        catch (...)
        {
            return 0;
        }
    }
    if (type == Type::BOOL)
        return bval ? 1 : 0;
    throw std::runtime_error("Cannot convert JSON object, array or null to integer");
}

bool Value::toBool() const
{
    if (type == Type::BOOL)
        return bval;
    if (type == Type::NUM)
        return nval != 0.0;
    if (type == Type::STR)
        return !sval.empty();
    return false;
}

bool Value::isInt() const
{
    return type == Type::NUM && isInteger;
}

// Env implementation
void Env::pushScope()
{
    stack.emplace_back();
    deleted.emplace_back();
}

void Env::popScope()
{
    if (!stack.empty())
    {
        stack.pop_back();
        deleted.pop_back();
    }
}

void Env::setVar(const std::string &k, const Value &v)
{
    if (stack.empty())
        pushScope();
    stack.back()[k] = v;
    deleted.back().erase(k);
}

std::optional<Value> Env::getVar(const std::string &k)
{
    for (size_t i = stack.size(); i > 0; --i)
    {
        auto it = stack[i - 1].find(k);
        if (it != stack[i - 1].end()) return it->second;
        if (current_object && i == object_scope && declared_fields.count(k))
            return Value::fromJson(current_object->at(k));
    }
    return std::nullopt;
}

void Env::assignVar(const std::string &k, const Value &v)
{
    for (size_t i = stack.size(); i > 0; --i)
    {
        auto it = stack[i - 1].find(k);
        if (it != stack[i - 1].end())
        {
            it->second = v;
            return;
        }
        if (current_object && i == object_scope && current_object->contains(k))
        {
            (*current_object)[k] = v.toJson();
            return;
        }
    }
    if (current_object)
    {
        (*current_object)[k] = v.toJson();
        declared_fields.insert(k);
        deleted_fields.erase(k);
    }
    else setVar(k, v);
}

void Env::deleteVar(const std::string &k)
{
    if (!stack.empty() && stack.back().erase(k))
    {
        deleted.back().insert(k);
        return;
    }
    if (current_object && declared_fields.count(k))
    {
        if (object_metadata && (k == "class" || k == "id"))
            throw std::runtime_error("Cannot delete object metadata: " + k);
        current_object->erase(k);
        declared_fields.erase(k);
        deleted_fields.insert(k);
        return;
    }
    throw std::runtime_error("Cannot delete variable outside current scope or undefined variable: " + k);
}

bool Env::wasDeleted(const std::string &k) const
{
    for (const auto &scope : deleted)
        if (scope.count(k)) return true;
    return current_object && deleted_fields.count(k);
}

// Interpreter implementation
Interpreter::Interpreter(json input)
{
    env.input = std::move(input);
    env.pushScope();
}

void Interpreter::execute(Program *program)
{
    for (auto &stmt : program->stmts)
    {
        execStmt(stmt.get());
    }
}

std::string Interpreter::getOutput(bool pretty) const
{
    if (pretty)
        return env.output.dump(2);
    else
        return env.output.dump();
}

Value Interpreter::evalExpr(Expr *e)
{
    if (auto literal = dynamic_cast<JsonExpr *>(e))
    {
        json value = nullptr;
        if (literal->kind == JsonExpr::Kind::OBJECT)
        {
            value = json::object();
            for (const auto &field : literal->fields)
                value[field.first] = evalExpr(field.second.get()).toJson();
        }
        else if (literal->kind == JsonExpr::Kind::ARRAY)
        {
            value = json::array();
            for (const auto &element : literal->elements)
                value.push_back(evalExpr(element.get()).toJson());
        }
        return Value::fromJson(value);
    }
    if (auto index = dynamic_cast<IndexExpr *>(e))
    {
        json target = evalExpr(index->target.get()).toJson();
        Value key = evalExpr(index->index.get());
        if (target.is_object() && key.type == Value::Type::STR)
        {
            if (!target.contains(key.sval))
                throw std::runtime_error("Missing JSON field: " + key.sval);
            return Value::fromJson(target.at(key.sval));
        }
        if (target.is_array() && key.type == Value::Type::NUM &&
            std::isfinite(key.nval) && key.nval == std::floor(key.nval))
        {
            if (key.nval < 0 || key.nval >= static_cast<double>(target.size()))
                throw std::runtime_error("JSON array index out of range");
            return Value::fromJson(target.at(static_cast<size_t>(key.nval)));
        }
        throw std::runtime_error("JSON index requires an object/string key or array/integer index");
    }
    if (auto lit = dynamic_cast<LiteralExpr *>(e))
        return evalLiteral(lit);
    if (auto id = dynamic_cast<IdentExpr *>(e))
        return evalIdent(id);
    if (auto u = dynamic_cast<UnaryExpr *>(e))
        return evalUnary(u);
    if (auto b = dynamic_cast<BinaryExpr *>(e))
        return evalBinary(b);
    if (auto c = dynamic_cast<CallExpr *>(e))
        return evalCall(c);
    if (auto a = dynamic_cast<AccessExpr *>(e))
        return evalAccess(a);
    throw std::runtime_error("Unknown expression node");
}

Value Interpreter::evalLiteral(LiteralExpr *lit)
{
    if (lit->kind == LiteralExpr::Kind::INTEGER)
        return Value::makeInt(lit->ival);
    if (lit->kind == LiteralExpr::Kind::FLOAT)
        return Value::makeNum(lit->dval);
    if (lit->kind == LiteralExpr::Kind::STRING)
        return Value::makeStr(lit->sval);
    if (lit->kind == LiteralExpr::Kind::BOOL)
        return Value::makeBool(lit->bval);

    // 默认返回值，不应该到达这里
    throw std::runtime_error("Unknown literal kind");
}

Value Interpreter::evalIdent(IdentExpr *id)
{
    if (id->name == "input") return Value::fromJson(env.input);
    auto val = env.getVar(id->name);
    if (val) return *val;

    // Preserve legacy bare field-name strings, except explicitly deleted names.
    if (env.current_object && !env.wasDeleted(id->name))
        return Value::makeStr(id->name);
    throw std::runtime_error("Undefined variable: " + id->name);
}

Value Interpreter::evalUnary(UnaryExpr *u)
{
    Value r = evalExpr(u->rhs.get());
    if (u->op == "!")
        return Value::makeBool(!r.toBool());
    if (u->op == "-")
        return Value::makeNum(-r.toNum());
    throw std::runtime_error("Unknown unary operator: " + u->op);
}

Value Interpreter::evalBinary(BinaryExpr *b)
{
    Value L = evalExpr(b->lhs.get());
    Value R = evalExpr(b->rhs.get());
    const std::string &op = b->op;

    if (op == "+")
    {
        // If either is string, do string concat
        if (L.type == Value::Type::STR || R.type == Value::Type::STR)
            return Value::makeStr(L.toStr() + R.toStr());
        // If both are integers, return integer
        if (L.type == Value::Type::NUM && R.type == Value::Type::NUM && L.isInteger && R.isInteger)
        {
            return Value::makeInt(static_cast<ll>(L.nval) + static_cast<ll>(R.nval));
        }
        // Otherwise return float
        return Value::makeNum(L.toNum() + R.toNum());
    }
    if (op == "-")
    {
        // If both are integers, return integer
        if (L.type == Value::Type::NUM && R.type == Value::Type::NUM && L.isInteger && R.isInteger)
        {
            return Value::makeInt(static_cast<ll>(L.nval) - static_cast<ll>(R.nval));
        }
        // Otherwise return float
        return Value::makeNum(L.toNum() - R.toNum());
    }
    if (op == "*")
    {
        // If both are integers, return integer
        if (L.type == Value::Type::NUM && R.type == Value::Type::NUM && L.isInteger && R.isInteger)
        {
            return Value::makeInt(static_cast<ll>(L.nval) * static_cast<ll>(R.nval));
        }
        // Otherwise return float
        return Value::makeNum(L.toNum() * R.toNum());
    }
    if (op == "/")
    {
        // Division always returns float to handle fractional results
        double r = R.toNum();
        if (r == 0.0)
            throw std::runtime_error("Division by zero");
        return Value::makeNum(L.toNum() / r);
    }
    if (op == "%")
    {
        ll r = R.toInt();
        if (r == 0)
            throw std::runtime_error("Modulo by zero");
        return Value::makeNum(static_cast<double>(L.toInt() % r));
    }
    if (op == "==")
    {
        if (L.type == R.type)
        {
            if (L.type == Value::Type::NUM)
                return Value::makeBool(L.nval == R.nval);
            if (L.type == Value::Type::STR)
                return Value::makeBool(L.sval == R.sval);
            if (L.type == Value::Type::BOOL)
                return Value::makeBool(L.bval == R.bval);
            if (L.type == Value::Type::JSON)
                return Value::makeBool(L.jval == R.jval);
        }
        return Value::makeBool(false);
    }
    if (op == "!=")
    {
        if (L.type == R.type)
        {
            if (L.type == Value::Type::NUM)
                return Value::makeBool(L.nval != R.nval);
            if (L.type == Value::Type::STR)
                return Value::makeBool(L.sval != R.sval);
            if (L.type == Value::Type::BOOL)
                return Value::makeBool(L.bval != R.bval);
            if (L.type == Value::Type::JSON)
                return Value::makeBool(L.jval != R.jval);
        }
        return Value::makeBool(true);
    }
    if (op == "<")
        return Value::makeBool(L.toNum() < R.toNum());
    if (op == ">")
        return Value::makeBool(L.toNum() > R.toNum());
    if (op == "<=")
        return Value::makeBool(L.toNum() <= R.toNum());
    if (op == ">=")
        return Value::makeBool(L.toNum() >= R.toNum());
    if (op == "&&")
        return Value::makeBool(L.toBool() && R.toBool());
    if (op == "||")
        return Value::makeBool(L.toBool() || R.toBool());

    throw std::runtime_error("Unknown binary operator: " + op);
}

Value Interpreter::evalCall(CallExpr *c)
{
    auto name = dynamic_cast<IdentExpr *>(c->callee.get());
    if (name && name->name == "input")
    {
        if (!c->args.empty()) throw std::runtime_error("input() takes no arguments");
        return Value::fromJson(env.input);
    }
    throw std::runtime_error("Unknown function");
}

Value Interpreter::evalAccess(AccessExpr *a)
{
    json target = evalExpr(a->target.get()).toJson();
    if (!target.is_object()) throw std::runtime_error("Member access requires a JSON object");
    if (!target.contains(a->member)) throw std::runtime_error("Missing JSON field: " + a->member);
    return Value::fromJson(target.at(a->member));
}

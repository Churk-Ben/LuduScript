#include "interpreter.h"
#include <stdexcept>

namespace
{
struct ScopeGuard
{
    Env &env;
    explicit ScopeGuard(Env &e) : env(e) { env.pushScope(); }
    ~ScopeGuard() { env.popScope(); }
};

struct ObjectGuard
{
    Env &env;
    std::optional<json> object;
    std::unordered_set<std::string> fields, deleted;
    size_t scope;
    bool metadata;
    ObjectGuard(Env &e, json value, bool reserveMetadata)
        : env(e), object(std::move(e.current_object)), fields(std::move(e.declared_fields)),
          deleted(std::move(e.deleted_fields)), scope(e.object_scope), metadata(e.object_metadata)
    {
        env.current_object = std::move(value);
        env.declared_fields.clear();
        env.deleted_fields.clear();
        env.object_scope = env.stack.size();
        env.object_metadata = reserveMetadata;
    }
    ~ObjectGuard()
    {
        env.current_object = std::move(object);
        env.declared_fields = std::move(fields);
        env.deleted_fields = std::move(deleted);
        env.object_scope = scope;
        env.object_metadata = metadata;
    }
};

bool matchesType(const Value &value, const std::string &type)
{
    return type == "json" || (type == "num" && value.type == Value::Type::NUM) ||
           (type == "str" && value.type == Value::Type::STR) ||
           (type == "bool" && value.type == Value::Type::BOOL);
}
}


void Interpreter::execStmt(Stmt *s)
{
    if (auto es = dynamic_cast<ExprStmt *>(s))
    {
        // Evaluate and ignore
        try
        {
            evalExpr(es->expr.get());
        }
        catch (const std::exception &ex)
        {
            throw std::runtime_error(std::string("Runtime error (line ") + std::to_string(es->line) + "): " + ex.what());
        }
        return;
    }

    if (auto as = dynamic_cast<AssignStmt *>(s))
    {
        env.assignVar(as->name, evalExpr(as->expr.get()));
        return;
    }

    if (auto ds = dynamic_cast<DelStmt *>(s))
    {
        try { env.deleteVar(ds->name); }
        catch (const std::exception &ex)
        {
            throw std::runtime_error("Runtime error (line " + std::to_string(ds->line) + "): " + ex.what());
        }
        return;
    }

    if (auto cs = dynamic_cast<ClassStmt *>(s))
    {
        if (env.stack.size() != 1 || env.current_object)
            throw std::runtime_error("Class templates must be defined at top level");
        if (!env.classes.emplace(cs->name, cs->fields).second)
            throw std::runtime_error("Duplicate class template: " + cs->name);
        return;
    }

    if (auto input = dynamic_cast<InputStmt *>(s))
    {
        if (!env.input.is_object())
            throw std::runtime_error("Input declarations require a JSON object");
        for (const auto &field : input->fields)
        {
            auto decl = static_cast<DeclStmt *>(field.get());
            Value value;
            if (env.input.contains(decl->name))
                value = Value::fromJson(env.input.at(decl->name));
            else if (decl->init || !decl->initBlock.empty())
                value = evalDecl(decl);
            else
                throw std::runtime_error("Missing required input field: " + decl->name);
            if (!matchesType(value, decl->type))
                throw std::runtime_error("Input field '" + decl->name + "' must have type " + decl->type);
            env.setVar(decl->name, value);
        }
        return;
    }

    if (auto output = dynamic_cast<OutputStmt *>(s))
    {
        json value = output->expr ? evalExpr(output->expr.get()).toJson()
                                  : buildObject(output->body, json::object());
        env.output.push_back(std::move(value));
        return;
    }

    if (auto ds = dynamic_cast<DeclStmt *>(s))
    {
        Value v = evalDecl(ds);
        // If inside object, write to object field, else to var
        if (env.current_object.has_value())
        {
            (*env.current_object)[ds->name] = v.toJson();
            env.deleted_fields.erase(ds->name);
            env.declared_fields.insert(ds->name);
        }
        else
        {
            env.setVar(ds->name, v);
        }
        return;
    }

    if (auto is = dynamic_cast<IfStmt *>(s))
    {
        Value cond = evalExpr(is->cond.get());
        if (cond.toBool())
        {
            execBlock(is->thenBody);
        }
        else
        {
            // Check elif conditions
            bool executed = false;
            for (auto &elif : is->elifs)
            {
                Value elifCond = evalExpr(elif.first.get());
                if (elifCond.toBool())
                {
                    execBlock(elif.second);
                    executed = true;
                    break;
                }
            }

            // Execute else block if no elif was executed
            if (!executed && !is->elseBody.empty())
            {
                execBlock(is->elseBody);
            }
        }
        return;
    }

    if (auto fs = dynamic_cast<ForStmt *>(s))
    {
        ll start = 1, end = 1, step = 1;

        if (fs->args.size() == 1)
        {
            // for(i, N) -> i from 1 to N
            end = evalExpr(fs->args[0].get()).toInt();
        }
        else if (fs->args.size() == 2)
        {
            // for(i, start, end) -> i from start to end
            start = evalExpr(fs->args[0].get()).toInt();
            end = evalExpr(fs->args[1].get()).toInt();
        }
        else if (fs->args.size() == 3)
        {
            // for(i, start, end, step)
            start = evalExpr(fs->args[0].get()).toInt();
            end = evalExpr(fs->args[1].get()).toInt();
            step = evalExpr(fs->args[2].get()).toInt();
        }

        // Iterate
        ScopeGuard scope(env);
        if (step == 0)
            step = 1;

        if (step > 0)
        {
            for (ll it = start; it <= end; it += step)
            {
                env.setVar(fs->iter, Value::makeInt(it));
                try
                {
                    // Execute statements directly without creating additional scope
                    for (auto &st : fs->body)
                        execStmt(st.get());
                }
                catch (const BreakException &)
                {
                    break;
                }
                catch (const ContinueException &)
                {
                    continue;
                }
            }
        }
        else
        {
            for (ll it = start; it >= end; it += step)
            {
                env.setVar(fs->iter, Value::makeInt(it));
                try
                {
                    // Execute statements directly without creating additional scope
                    for (auto &st : fs->body)
                        execStmt(st.get());
                }
                catch (const BreakException &)
                {
                    break;
                }
                catch (const ContinueException &)
                {
                    continue;
                }
            }
        }
        return;
    }

    if (auto os = dynamic_cast<ObjStmt *>(s))
    {
        Value id = evalExpr(os->idExpr.get());
        json object = {{"class", os->className},
                       {"id", id.type == Value::Type::NUM ? id.toJson() : json(id.toStr())}};
        object = buildObject(os->body, std::move(object), true);
        auto schema = env.classes.find(os->className);
        if (schema != env.classes.end())
        {
            json exported = {{"class", object.at("class")}, {"id", object.at("id")}};
            for (const auto &field : schema->second)
            {
                if (!object.contains(field))
                    throw std::runtime_error("Missing export field '" + field + "' in class '" + os->className + "'");
                exported[field] = object.at(field);
            }
            object = std::move(exported);
        }
        env.output.push_back(std::move(object));
        return;
    }

    if (auto bs = dynamic_cast<BreakStmt *>(s))
    {
        // 执行break语句块中的语句
        for (const auto &stmt : bs->body)
        {
            execStmt(stmt.get());
        }
        throw BreakException();
    }

    if (auto cs = dynamic_cast<ContinueStmt *>(s))
    {
        // 执行continue语句块中的语句
        for (const auto &stmt : cs->body)
        {
            execStmt(stmt.get());
        }
        throw ContinueException();
    }

    throw std::runtime_error("Unknown statement node");
}

// Helper function to execute if statement and return its value
Value Interpreter::execIfWithReturn(IfStmt *is)
{
    Value cond = evalExpr(is->cond.get());
    if (cond.toBool())
    {
        return execBlockWithReturn(is->thenBody);
    }
    else
    {
        // Check elif conditions
        for (auto &elif : is->elifs)
        {
            Value elifCond = evalExpr(elif.first.get());
            if (elifCond.toBool())
            {
                return execBlockWithReturn(elif.second);
            }
        }

        // Execute else block if available
        if (!is->elseBody.empty())
        {
            return execBlockWithReturn(is->elseBody);
        }
    }

    // No matching condition, return default value
    return Value::makeNum(0.0);
}

// Helper function to execute block and return the last expression value
Value Interpreter::execBlockWithReturn(const std::vector<StmtPtr> &body)
{
    ScopeGuard scope(env);

    Value lastValue = Value::makeNum(0.0);
    bool hasValue = false;

    for (size_t i = 0; i < body.size(); ++i)
    {
        auto &stmt = body[i];
        bool isLastStmt = (i == body.size() - 1);

        if (isLastStmt)
        {
            if (auto exprStmt = dynamic_cast<ExprStmt *>(stmt.get()))
            {
                // Last statement is an expression, return its value
                lastValue = evalExpr(exprStmt->expr.get());
                hasValue = true;
            }
            else
            {
                execStmt(stmt.get());
            }
        }
        else
        {
            execStmt(stmt.get());
        }
    }

    return hasValue ? lastValue : Value::makeNum(0.0);
}

void Interpreter::execBlock(const std::vector<StmtPtr> &body)
{
    ScopeGuard scope(env);
    for (auto &st : body)
        execStmt(st.get());
}

Value Interpreter::evalDecl(DeclStmt *ds)
{
    Value v;
    if (!ds->initBlock.empty())
    {
        // Create new scope for the initialization block
        ScopeGuard scope(env);

        // Keep object context active so fields can be accessed in initialization blocks
        // This is required by SYNTAX.md specification

        // Execute statements in the block and track the last expression value
        Value lastExprValue;
        bool hasLastExpr = false;
        std::string lastVar;

        for (size_t i = 0; i < ds->initBlock.size(); ++i)
        {
            auto &stmt = ds->initBlock[i];
            bool isLastStmt = (i == ds->initBlock.size() - 1);

            // Check if this is an expression statement (the last expression should be returned)
            if (auto exprStmt = dynamic_cast<ExprStmt *>(stmt.get()))
            {
                lastExprValue = evalExpr(exprStmt->expr.get());
                hasLastExpr = true;
            }
            // Special handling for if statements that can return values
            else if (isLastStmt)
            {
                if (auto ifStmt = dynamic_cast<IfStmt *>(stmt.get()))
                {
                    // For if statements as the last statement, we need to capture their return value
                    lastExprValue = execIfWithReturn(ifStmt);
                    hasLastExpr = true;
                }
                else
                {
                    execStmt(stmt.get());
                    // If it's a declaration, track it as potential last variable
                    if (auto innerDecl = dynamic_cast<DeclStmt *>(stmt.get()))
                    {
                        lastVar = innerDecl->name;
                    }
                }
            }
            else
            {
                execStmt(stmt.get());
                // If it's a declaration, track it as potential last variable
                if (auto innerDecl = dynamic_cast<DeclStmt *>(stmt.get()))
                {
                    lastVar = innerDecl->name;
                }
            }
        }

        // Get the final value: prefer last expression, then last declared variable
        Value blockResult;
        bool hasResult = false;

        if (hasLastExpr)
        {
            blockResult = lastExprValue;
            hasResult = true;
        }
        else if (!lastVar.empty())
        {
            auto varValue = env.getVar(lastVar);
            if (varValue.has_value())
            {
                blockResult = varValue.value();
                hasResult = true;
            }
        }

        // Set the final value
        if (hasResult)
        {
            v = blockResult;
        }
        else
        {
            // No valid result, use default
            if (ds->type == "num")
                v = Value::makeNum(0.0);
            else if (ds->type == "str")
                v = Value::makeStr("");
            else if (ds->type == "bool")
                v = Value::makeBool(false);
        }
    }
    else if (ds->init.has_value())
    {
        v = evalExpr(ds->init->get());
    }
    else
    {
        // Default values
        if (ds->type == "num")
            v = Value::makeNum(0.0);
        else if (ds->type == "str")
            v = Value::makeStr("");
        else if (ds->type == "bool")
            v = Value::makeBool(false);
    }

    return v;
}

json Interpreter::buildObject(const std::vector<StmtPtr> &body, json object, bool metadata)
{
    ScopeGuard scope(env);
    ObjectGuard context(env, std::move(object), metadata);
    for (const auto &stmt : body) execStmt(stmt.get());
    return *env.current_object;
}

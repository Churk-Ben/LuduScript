# LuduScript 语法规范

## 文法与语法分析树

[grammar/luduscript.ebnf](../grammar/luduscript.ebnf) 保存递归下降分析器的规则。
它在构建时嵌入程序，由 `--debug parser` 和 `--debug all` 校验实际解析记录，
随后以文本树展示语法层次。`--debug ast` 保持原有的抽象语法树 JSON 格式。

EBNF 使用 `名称 = 产生式 ;` 定义规则，双引号表示终结符文本，`IDENT`、`NUMBER`、
`STRING`、`END` 表示 Token 类别；`|` 表示选择，圆括号分组，方括号表示可选，
花括号表示零次或多次重复，`#` 开始行注释。标识符、数字、字符串的内部构词规则由词法分析器处理。

| 文法规则 | 解析函数 | 含义 |
| --- | --- | --- |
| `Program` / `Statement` / `Block` | `parseProgram` / `parseStmt` / `parseBlock` | 程序、语句与语句块 |
| `Expr` / `LogicalOr` / `LogicalAnd` | `parseExpr` / `parseLogicalOr` / `parseLogicalAnd` | 表达式入口与逻辑运算 |
| `Equality` / `Comparison` | `parseEquality` / `parseComparison` | 相等与大小比较 |
| `E` | `parseAddition` | 算术表达式：加减 |
| `T` | `parseMultiplication` | 项：乘除和取模 |
| `F` | `parseUnary` | 因子：单目运算或基本表达式 |
| `Primary` / `Postfix` | `parsePrimary` / `parseCall` | 基本表达式、调用、索引与成员访问 |

调试模式在解析函数进入、退出以及消费 Token 时记录树，因此包含源码中的括号、界符和行列位置。
输出保留 `E/T/F` 层次，折叠仅向下传递的表达式层次及空 `Postfix`，便于观察优先级；
校验使用折叠前的完整记录。重复与可选部分直接列出实际出现的子节点，不额外展开 `E'` 或空串节点。
同层二元运算按从左到右顺序列出，解析器构造 AST 时保持左结合。

文法校验检查每个非终结符的子节点序列是否匹配对应产生式，并递归检查子规则。
这份文法用于约束和展示手写解析器，并非自动生成解析器的入口；普通执行和 `--debug ast`
不创建分析记录。输入声明、重复字段、`output` 花括号分支选择等附加约束仍由 C++ 处理，
相关说明保留在文法文件中。

增加语法时，同步修改解析实现和 EBNF：新增解析单元用 `RuleScope` 关联规则名，Token 经
`consume()` 自动记录；补充正反例，并运行 `ctest --test-dir build --output-on-failure`。
`parser` 测试会覆盖已有示例、检查树的终结符与词法输出一致；文法测试检查不一致的规则记录会被拒绝。
修改文法会触发 CMake 重新配置并嵌入新版本，构建后的程序可以脱离源码目录运行。

## 语法概览

```text
声明语句:
    对象声明:
        obj("className", idExpr) {}

    变量声明:
        num(varName) {}
        str(varName) {}
        bool(varName) {}
        json(varName) {}

    导出样板类:
        class("className") { field1; field2; }

    删除绑定:
        del(varName)

控制语句:
    分支语句:
        if(condExpr) {}
        elif(condExpr) {}
        else {}    
    循环语句:
        for(iterVarName, countExpr) {}
        for(iterVarName, start, end) {}
        for(iterVarName, start, end, step) {}
    流程语句:
        continue {}
        break {}   

输入输出语句:
    input { num(count); str(name) { "default" } }
    output({"key": expression})
    output { num(count) { expression } }
```

## 基本概念

### 注释

`//`后的部分称做注释.会被解释器忽略。

> 注:LuduScript没有加入多行注释的计划

### 字面量, 标识符和操作符

1. 字面量

    直接表示值的量. 如`1.2`,`10`,`true`,`false`,`"HelloWorld"`等

2. 标识符

    用来承载字面量的符号. 如 `a`,`_bc`等

    > 注:可以用标识符承载标设符.

3. 操作符

    用来连接字面量和标识错的符号. 如`+`,`-`,`*`,`/`,`%`,`==`,`!=`,`<`,`<=`,`>`,`>=`等

    **算术操作符**

    - `+` (加法)
    - `-` (减法)
    - `*` (乘法)
    - `/` (除法)
    - `%` (取模)

    **比较操作符**

    - `==` (等于)
    - `!=` (不等于)
    - `<` (小于)
    - `>` (大于)
    - `<=` (小于等于)
    - `>=` (大于等于)

    **逻辑操作符**

    - `&&` (逻辑与)
    - `||` (逻辑或)
    - `!` (逻辑非)

    **一元操作符**

    - `-` (负号)
    - `!` (逻辑非)

### 表达式

由字面量, 标识符和操作符构成

1. 计算表达式
    如`1+2`,`"a"+"b"`,`true&false`等

2. 赋值表达式
    如`a=1`,`b="a"`,`c=true`等

    > 注:单独的标识符也是表达式,但是字面量和操作符不能单独作为表达式.

### 语句

在`{}`内的表达式可以称为语句。

### 语句块

语句块由大括号`{}`包围的语句和`{}`的前置构成. 你可以将表达式填充语句块, 也可以嵌套多个语句块.

## 变量

### 变量规则

- 变量名必须以字母或下划线开头，后面可以跟字母、数字或下划线
- 变量名区分大小写
- 变量名不能使用保留关键字

### 变量的类型

LuduScript 支持 `num`、`str`、`bool` 和 `json` 声明。

- Num 包含整型和浮点型
- Str 包含单个字符和字符串
- Bool 用于布尔运算
- Json 用于保存 JSON 对象、数组、null，也可保存数字、字符串和布尔值；空初始化默认值为 `null`

### 变量的声明

```lud
num(number) {}
str(string) {}
bool(boolean) {}
```

声明的变量会拥有默认值：`0`、`""`、`false`.

### 变量的赋值

使用 `=` 赋值运算符. 可以先声明，再赋值，也可以声明的同时赋值.

在{}内也可以书写复杂的语句块，支持以下语法：

**简单赋值**：

```lud
num(变量名) {
    // 语句块
    num(i) { 10 }
    num(j) { 20 }
    i + j  // 最后一个表达式的值会作为变量的值
    i * j  // 支持多个表达式, 但只有最后一个表达式的值会被返回
}
```

**支持条件语句**：

```lud
num(hp) {
    num(base_hp) { 100 }
    if(level > 10) {
        num(bonus) { 50 }
    } else {
        num(bonus) { 20 }
    }
    num(total) { base_hp + bonus }
    total  // 返回计算结果
}
```

**支持循环语句**：

```lud
num(total_damage) {
    num(sum) { 0 }
    for(i, 1, 5) {
        num(sum) { sum + i * 10 }
    }
    sum  // 返回累计结果
}
```

### 作用域

变量的作用域分为全局作用域和局部作用域。

- 全局作用域：当变量在所有`obj() {}`语句块外部声明时, 在整个脚本文件中都可见
- 局部作用域：当变量在语句块内部声明时, 变量在所在同级和所有子级语句块中可见

## 对象

```lud
obj("类名", ID表达式) {
    // 对象属性定义
    num(属性名) { 值 }
    str(属性名) { 值 }
    bool(属性名) { 值 }
}
```

### 对象字段相互引用

对象内部的字段(即声明的变量)可以相互引用，支持复杂的计算逻辑：

```lud
num(bonus_per_level) { 2 }

obj("Equipment", 1001) {
    num(base_attack) { 10 }
    num(enhance_level) { 3 }
    
    // 字段可以引用同一对象内的其他字段
    num(bonus_attack) {
        bonus_per_level * enhance_level 
    }
    
    // 计算最终攻击力
    num(final_attack) {
        base_attack + bonus_attack
    }
}
```

**字段引用规则**：

- 字段必须在引用前已经声明
- 支持在初始化块内引用同一对象的其他已声明字段
- 字段引用遵循声明顺序，不能前向引用

**基本属性**：

- 对象会自动添加 `class` 和 `id` 字段
- 所有创建的对象会输出到JSON数组中

### 导出样板类

```lud
class("Card") { name; power; }

obj("Card", 1) {
    num(base) { 10 }
    str(name) { "Knight" }
    num(power) { base * 2 }
}
```

输出为 `[{"class":"Card","id":1,"name":"Knight","power":20}]`。

- `class` 是导出字段清单，不创建对象，不提供继承、构造函数或默认字段值。
- 必须在顶层、对应 `obj` 执行之前定义，按类名匹配；同名样板不能重复定义。
- 字段可以用标识符或字符串表示，以分号、逗号或空白分隔；重复字段会报错。
- `class` 和 `id` 始终保留；空清单只导出这两个字段。
- 未列出的字段仍可参与对象内部计算，但不会导出；清单中缺失的字段（包括被 `del` 删除的字段）会报错。
- 没有对应样板的对象保持原有行为，导出所有字段。

## 删除变量绑定

```lud
num(value) { 10 }
del(value);           // 也可以写 del value;
num(value) { 20 }     // 删除后可重新声明
```

`del` 删除名字与值的绑定，不是指针解引用运算。普通变量只能删除当前作用域的绑定，不能从子作用域删除外层变量；不存在或重复删除的名字会报错。删除局部同名变量后，外层同名变量重新可见。

对象沿用现有字段模型：对象内部的声明（包括初始化块和条件块中的声明）都是对象字段，属于整个对象的构建上下文。在对象内部可以用 `del` 删除这些字段，删除后也不会导出；不会影响已计算出的其他值。`output` 字段声明块使用同样规则。普通局部变量与字段同名时优先删除当前作用域的局部变量。

```lud
obj("Card", 1) {
    num(temp) { 10 }
    num(power) { temp * 2 }
    del(temp);
}
```

结果仅包含 `class`、`id`、`power`。删除后再读取名字会报错（如果存在外层同名变量，则读取外层绑定）。

## JSON 输入与输出

### 外部输入

```bash
./build/bin/luduscript examples/in/json_io.gen --input examples/data/cards.json --pretty
cat examples/data/cards.json | ./build/bin/luduscript examples/in/json_io.gen --input -
./build/bin/luduscript examples/in/json_io.gen -i examples/data/cards.json -o cards.json
```

`--input` / `-i` 接收 JSON 文件，`--input -` 从标准输入读取一个完整 JSON 值；也支持 `--input=文件名`。未提供输入时默认为 `{}`。无效 JSON、多个连续 JSON 值、缺失文件或缺失选项参数会报错。

脚本可以直接访问只读输入 `input`，也可以调用 `input()` 取得相同数据：

```lud
num(count) { input.count }
str(first_name) { input.cards[0].name }
json(payload) { input() }
output({"first": first_name, "original": payload});
```

成员访问使用 `value.name` 或 `value["name"]`；关键字、含空格或符号的键名使用方括号形式。数组从 `0` 开始索引，缺失键、越界或非整数索引会报错。对象、数组、null 以及布尔值可以原样传递，不会转换为字符串。

### 输入字段声明

```lud
input {
    num(count);                         // 必填
    str(prefix) { "Card" }             // 缺失时使用默认值
    bool(enabled) { true }
    json(metadata) { {"tags": []} }
    num(double_count) { count * 2 }     // 默认值可引用先前字段
}
```

`input { ... }` 从外部 JSON 对象读取同名键，绑定到当前变量作用域，只允许字段声明。`num`、`str`、`bool` 严格校验 JSON 类型，`json` 接受任意 JSON 值；不会把数字字符串或布尔值隐式转换成数字。重复字段、缺少必填字段和类型不匹配均报错。空初始化块（如 `num(count) {}`）也表示必填；有默认值的初始化块只在键缺失时执行。显式 `null` 视为已提供的值，只有 `json` 字段接受它。额外输入键保留在原始 `input` 中，不自动声明成变量。

### 显式输出

```lud
output({"count": count, "nested": {"ok": true}, "items": [1, null, "x"]});
output { "count": count }             // JSON 对象形式也可省略圆括号

output {
    num(total) { count }
    str(status) { "ok" }
    json(extra) { metadata }
}
```

`output(JSON表达式)` 输出表达式的值；`output { 字段声明/控制语句 }` 构建并输出一个 JSON 对象，不自动添加 `class`、`id`，也不应用样板。输出块内可以使用条件、循环和 `del`，字段在块外不可见。`output {}` 输出空对象。

每条 `output` 和每个完成的 `obj` 都按执行顺序向最终 JSON 数组追加一项；输出数组不会展开，多次输出不会覆盖先前结果。输出在程序成功执行后统一写入标准输出或 `--output` 指定的文件。

JSON 表达式支持双引号键、嵌套对象、数组、`null`、布尔值、整数、小数和指数记法；值的位置还可使用普通表达式。字符串遵循 JSON 转义规则（包括 `\uXXXX`）；重复对象键和尾逗号会报错。完整示例见 [json_io.gen](../examples/in/json_io.gen)。

## 控制流语句

### 条件语句

```lud
if(条件表达式) {
    // 语句块
}
elif(条件表达式) {
    // 语句块  
}
else {
    // 语句块
}
```

### 循环语句

```lud
for(迭代变量, 总数) {           // 从1到总数
    // 语句块
}

for(迭代变量, 起始值, 结束值) { // 从起始值到结束值
    // 语句块
}

for(迭代变量, 起始值, 结束值, 步长) {
    // 语句块
}
```

> luduScript 将不会支持无限循环 (即不会加入 while(){} 语句块)

### 流程语句

```lud
// 跳出语句块
break {
    // 跳出时执行的语句
}

// 跳转至语句块结尾
continue {
    // 跳转时执行的语句
}
```

## 语法特点

1. **面向对象生成**：主要用于生成JSON格式的对象数据
2. **数据类型**：支持基本类型和 JSON 值，输入声明校验外部数据类型
3. **作用域管理**：支持块级作用域和变量栈
4. **表达式优先级**：按标准数学运算优先级处理
5. **灵活的for循环**：支持1-3个参数的不同循环模式
6. **复杂初始化块**：支持在变量初始化块内使用条件语句、循环语句等复杂逻辑
7. **对象字段引用**：对象内部字段可以相互引用，支持复杂的计算和依赖关系
8. **显式导出控制**：使用样板类筛选字段，或用 `del` 移除临时字段

## 输出格式

解释器执行后会生成JSON数组，包含所有创建的对象和显式 `output` 值。通过 `obj` 创建的对象都有：

- `class`: 对象类名
- `id`: 对象ID
- 其他用户定义的属性

这个语言特别适合用于游戏开发中的卡牌、道具、角色等游戏对象的批量生成和配置。

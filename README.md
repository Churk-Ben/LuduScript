# LuduScript

一个专为游戏卡牌生成设计的领域特定语言（DSL）。LuduScript 允许您使用简洁的脚本语法来定义和生成各种类型的游戏卡牌，如扑克牌、狼人杀卡牌等。

> 当前为 LuduScript.Gen. 敬请期待 LuduScript.Lds 完全体!

## 特性

- 🎯 **专门为游戏卡牌设计** - 内置对卡牌属性、套装、数值等概念的支持
- 📝 **简洁的语法** - 易于学习和使用的脚本语言
- 🔄 **灵活的输出格式** - 支持JSON等多种输出格式
- 🎲 **丰富的内置函数** - 提供随机数生成、数组操作等实用功能
- 🏗️ **模块化架构** - 清晰的词法分析、语法分析和解释执行分离
- 🔧 **跨平台支持** - 支持Windows、Linux和macOS

## 快速开始

### 构建项目

#### 使用CMake（推荐）

```bash
# 创建构建目录
mkdir build
cd build

# 配置项目
cmake .. -DCMAKE_BUILD_TYPE=Release

# 构建
cmake --build . --config Release
```

#### Windows平台

```cmd
# 使用PowerShell或命令提示符
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release
```

#### Linux/macOS平台

```bash
# 创建构建目录并构建
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

### 运行示例

构建完成后，您可以运行预置的示例脚本：

```bash
# 运行基本语法示例
./bin/luduscript examples/in/e1.gen

# 生成扑克牌
./bin/luduscript examples/in/poker.gen

# 使用输出重定向保存结果
./bin/luduscript examples/in/poker.gen --output output/poker_cards.json

# JSON 输入、样板类和显式输出（Debug 构建使用 luduscript_d）
./bin/luduscript examples/in/json_io.gen --input examples/data/cards.json --pretty

# 查看命令行帮助；选项也可以放在脚本路径之前
./bin/luduscript --help
./bin/luduscript --pretty --input examples/data/cards.json examples/in/json_io.gen
```

命令行参数由 CLI11 解析，支持 `-h/--help`、长短选项和 `--input=文件名` / `--output=文件名`。
以 `-` 开头的脚本文件名可放在 `--` 后面，例如 `luduscript -- -script.gen`。
输入输出文件名若以 `--` 开头或与选项同名，请加 `./` 前缀，例如 `--output ./--pretty`。
缺失必填参数、空文件路径和未知选项会报错。CLI11 和 nlohmann/json 随源码统一放在 `lib/`，构建时无需下载依赖。

## 语法示例

```lud
input { num(count) { 2 } }
class("Card") { power; }

for(i, count) {
    obj("Card", i) {
        num(temp) { i * 10 }
        num(power) { temp + 1 }
        del(temp);
    }
}

output({"generated": count});
output { str(status) { "ok" } }
```

`del` 删除当前作用域的变量绑定或当前对象字段；`class` 指定对象导出的字段，保留 `class/id`。输入同时支持 `--input` JSON 文件、`input.xxx` 直接读取，以及 `input { ... }` 字段声明和默认值；输出支持 JSON 表达式和字段声明块。

详细规则见 [语法规范](docs/syntax.md)，完整示例见 [json_io.gen](examples/in/json_io.gen)。

## 项目结构

```text
LuduScript/
├── src/                   # 源代码文件
│   ├── main.cpp          # CLI11 命令行入口
│   ├── runner.cpp        # 文件读写与解释执行
│   ├── lexer.cpp         # 词法分析器
│   ├── parser.cpp        # 语法分析器
│   ├── parser_expr.cpp   # 表达式解析
│   ├── interpreter.cpp   # 解释器核心
│   ├── interpreter_stmt.cpp # 语句执行
│   ├── ast.cpp           # 抽象语法树
│   └── ludus_legacy/     # 遗留代码
│       └── LuduScript.cpp
├── include/              # 项目自身的头文件
│   ├── runner.h          # RunOptions 与执行入口
│   ├── lexer.h
│   ├── parser.h
│   ├── interpreter.h
│   ├── ast.h
│   └── debug.h
├── lib/                  # 第三方头文件依赖
│   ├── CLI11/           # 命令行解析库、版本说明及许可证
│   │   └── CLI11.hpp
│   └── nlohmann/        # JSON 库（许可证包含在头文件中）
│       └── json.hpp
├── examples/             # 示例和测试文件
│   ├── in/              # 输入示例文件
│   │   ├── e1.gen       # 基本语法示例
│   │   ├── e2.gen       # 更多示例...
│   │   ├── ...
│   │   └── poker.gen    # 扑克牌生成示例
│   └── out/             # 输出结果文件
│       ├── e1.json
│       ├── e2.json
│       ├── ...
│       └── poker.json
├── docs/                # 文档
│   └── syntax.md        # 语法规范文档
├── build/               # 构建文件（生成）
├── CMakeLists.txt       # CMake构建配置
├── LICENSE              # 许可证文件
├── .gitignore           # Git忽略文件配置
└── README.md            # 本文件
```

## 功能特性

### 当前支持的功能

#### 核心语言特性

- **变量声明和赋值** - 支持 `num`、`str`、`bool`、`json` 类型的变量和 `del` 删除绑定
- **对象创建** - 使用 `obj("类名", id)` 语法创建结构化对象
- **控制流** - 支持 `if/else` 条件语句和 `for` 循环
- **表达式计算** - 支持算术运算、逻辑运算和比较运算
- **作用域管理** - 支持嵌套作用域和变量查找
- **JSON输出** - 自动将对象序列化为JSON格式
- **导出样板类** - 用 `class("类名") { 字段; }` 指定导出字段
- **JSON输入输出** - 外部 JSON 输入、输入字段校验和默认值，以及显式 `output` 输出

#### 数据类型

- **数字** - 整数和浮点数，自动类型推断
- **字符串** - 支持转义字符的文本数据
- **布尔值** - `true`/`false` 逻辑值
- **对象** - 键值对集合，自动输出到结果

#### 语法特性

- **复杂初始化块** - 变量可以使用包含控制流的代码块初始化
- **嵌套作用域** - 支持在初始化块中声明临时变量
- **条件表达式** - 在初始化块中使用条件逻辑
- **循环结构** - 支持带步长的for循环：`for(变量, 起始值, 结束值[, 步长])`

#### 内置函数（开发中）

- `print(value)` - 打印值到控制台  
- `random(min, max)` - 生成指定范围内的随机数
- `shuffle(array)` - 随机打乱数组
- `length(array)` - 获取数组长度
- `push(array, value)` - 向数组添加元素
- `pop(array)` - 从数组移除最后一个元素

#### 高级特性（规划中）

- **数组操作** - JSON 数组已支持字面量、读取和输出；修改操作待实现
- **函数定义** - 用户自定义函数
- **模块系统** - 代码模块化和导入
- **错误处理** - 异常处理机制

## 开发

### 运行测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

# 也可直接运行 CLI 集成测试（需要 Python 3）
python3 tests/test_language.py build/bin/luduscript
```

### 添加新功能

1. 在相应的头文件中声明新功能
2. 在对应的源文件中实现
3. 更新解释器以支持新语法
4. 同步更新 `grammar/luduscript.ebnf`，为新增解析规则记录 `RuleScope`
5. 添加测试用例，覆盖普通执行、`--debug parser` 和 `--debug ast`

### 调试

使用 `--debug <阶段>` 查看输入脚本的分析结果，Release 和 Debug 构建均支持：

```bash
# 词法分析：逐行显示 Token 的行号、列号、类型、文本（包含 END）
./bin/luduscript --debug lexer examples/in/e1.gen

# AST：以缩进 JSON 展示抽象语法树，包含节点类型、行号和子节点
./bin/luduscript examples/in/e1.gen --debug ast

# 语法分析树：展示文法层次、终结符和行列位置
./bin/luduscript examples/in/parser_demo.gen --debug parser

# all 依次展示 Token、语法分析树和 AST
./bin/luduscript examples/in/e1.gen --debug all

# 保存调试结果，也支持 --debug=ast
./bin/luduscript examples/in/e1.gen --debug=ast --output ast.txt
```

调试模式只运行所选分析阶段，不执行脚本，也不读取 `--input` JSON 或标准输入。
`lexer` 模式不要求语法正确；`ast` / `parser` 模式要求语法正确，但不会校验运行时变量或输入数据。
结果默认写入标准输出，指定 `--output` 时写入文件；AST 始终缩进显示，无需 `--pretty`。
Token 文本采用 JSON 字符串转义（字符串 Token 展示解码后的值），换行、制表符等不会破坏输出布局。
词法输出列为 `line / column / kind / text`，行列从 1 开始，指向 Token 在源代码中的起始位置。
列号按 UTF-8 字符计数，制表符计为一个字符；转义序列按源代码字符计数，不按解码后的文本计数。
语法错误也会报告当前 Token 的行、列；AST 节点仍保留原有的 `line` 字段。
发现非法 Token 时仍输出完整 Token 列表，以 `UNKNOWN` 标记并返回退出码 1；
语法错误同样返回退出码 1，错误信息写入标准错误。`all` 遇到词法错误后不再生成语法分析树和 AST。
缺失或不支持的调试阶段会由命令行参数校验报错。

词法实验样例可用 `./build/bin/luduscript examples/in/lexer_demo.gen --debug lexer` 运行。
样例覆盖标识符、整数、小数、字符串、关键字、运算符、界符和注释；末尾故意加入 `@`，
用于展示非法字符的行列位置及继续扫描，预期退出码为 1。

`--debug parser` 展示现有递归下降解析器记录的语法分析树，`E / T / F` 分别表示
算术表达式、项、因子；未参与运算的逻辑表达式等单子节点层次会折叠，终结符保留 `[行:列]`。
例如 `a + b * c` 中，`+` 位于 `E` 下，`*` 位于右侧的 `T` 下。
该模式不执行脚本，因此可以分析尚未声明的变量；原有 AST JSON 输出请使用 `--debug ast`。

项目维护一份可机器读取的 [EBNF 文法](grammar/luduscript.ebnf)。`parser` 模式会用它校验完整的
解析记录，再输出树；缺失规则或规则与解析结果不符会报错。文法在构建时嵌入可执行文件，
修改后重新构建即可，不依赖运行目录。文法记法、解析函数映射与维护方式见
[文法与语法分析树](docs/syntax.md#文法与语法分析树)。

使用调试版本进行开发：

```bash
# CMake调试构建
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug
cmake --build . --config Debug

# 运行调试版本
./bin/luduscript_d examples/in/e1.gen
```

## 贡献

欢迎提交问题报告和功能请求！如果您想贡献代码：

1. Fork 本项目
2. 创建功能分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 开启 Pull Request

## 许可证

本项目采用 Apache 2.0 许可证 - 查看 [LICENSE](LICENSE) 文件了解详情。

## 更新日志

### v1.0.0

- 初始版本发布
- 基本的脚本语言功能
- 扑克牌和狼人杀卡牌生成示例
- 跨平台构建支持
- 模块化代码架构

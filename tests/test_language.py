"""CLI integration tests. Run: python3 tests/test_language.py <luduscript binary>."""

import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

BINARY = str(Path(sys.argv.pop(1)).resolve())
ROOT = Path(__file__).resolve().parents[1]


class LanguageTests(unittest.TestCase):
    def invoke(self, source, data=None, args=(), stdin=None):
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "test.gen"
            script.write_text(source, encoding="utf-8")
            options = list(args)
            if data is not None:
                payload = Path(directory) / "input.json"
                payload.write_text(json.dumps(data), encoding="utf-8")
                options = ["--input", str(payload)] + options
            return subprocess.run(
                [BINARY, str(script), *options],
                input=stdin,
                text=True,
                capture_output=True,
                timeout=10,
            )

    def output(self, source, expected, data=None, **kwargs):
        result = self.invoke(source, data, **kwargs)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout), expected)

    def error(self, source, message, data=None, **kwargs):
        result = self.invoke(source, data, **kwargs)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(message, result.stderr)
        self.assertEqual(result.stdout, "")

    def test_delete_redeclare_and_shadow(self):
        self.output(
            """num(x) { 1 }
            if(true) { num(x) { 2 } del(x); output({"x": x}); }
            del x; num(x) { 3 } output({"x": x});""",
            [{"x": 1}, {"x": 3}],
        )
        self.error("num(x) { 1 } del(x); output(x);", "Undefined variable: x")
        self.error("num(x) { 1 } if(true) { del(x); }", "outside current scope")
        self.error("del(missing);", "undefined variable")
        self.error("num(x) { 1 } del(x); del(x);", "undefined variable")
        self.error("del(x + 1);", "Expected ')'")

    def test_delete_object_fields(self):
        self.output(
            """obj("Card", 1) {
            num(temp) { 10 } num(power) { temp * 2 } del(temp);
        }""",
            [{"class": "Card", "id": 1, "power": 20}],
        )
        self.error(
            'obj("Card", 1) { num(x) { 1 } del(x); num(y) { x } }',
            "Undefined variable: x",
        )
        self.output(
            """obj("Card", 1) {
            num(power) { num(temp) { 10 } num(result) { temp * 2 }
                         del(temp); result }
            del(result);
        }""",
            [{"class": "Card", "id": 1, "power": 20}],
        )
        self.output(
            'obj("A", 1) { num(x) {1} del x; num(x) {2} }',
            [{"class": "A", "id": 1, "x": 2}],
        )
        self.error(
            'obj("A", 1) { num(id) {2} del(id); }', "Cannot delete object metadata"
        )
        self.output("output { num(id) {1} del(id); }", [{}])

    def test_class_export_filter(self):
        self.output(
            """class("Card") { name; power; }
            for(i, 2) { obj("Card", i) {
                str(name) { "card" } num(temp) { i * 10 }
                num(power) { temp + 1 }
            } }
            obj("Other", 3) { num(temp) { 5 } }""",
            [
                {"class": "Card", "id": 1, "name": "card", "power": 11},
                {"class": "Card", "id": 2, "name": "card", "power": 21},
                {"class": "Other", "id": 3, "temp": 5},
            ],
        )
        self.output(
            'class("Empty") {} obj("Empty", 1) { num(temp) { 2 } }',
            [{"class": "Empty", "id": 1}],
        )
        self.output(
            'class("A") { "id", "class", x } obj("A", 1) { num(x) {2} }',
            [{"class": "A", "id": 1, "x": 2}],
        )

    def test_class_errors(self):
        self.error('class("A") { x } obj("A", 1) {}', "Missing export field 'x'")
        self.error(
            'class("A") { x } obj("A", 1) {num(x){1} del(x);}',
            "Missing export field 'x'",
        )
        self.error('class("A") { x; x; }', "Duplicate export field")
        self.error('class("A") {} class("A") {}', "Duplicate class template")
        self.error('if(true) { class("A") {} }', "top level")
        self.error('class("A") {', "Expected export field name")

    def test_json_expressions_and_access(self):
        self.output(
            """json(payload) { {"items": [1, {"name": "卡牌"}, null], "ok": true} }
            output({"name": payload.items[1].name, "none": payload["items"][2],
                    "nested": [payload, false, -2.5, 1e2]});
            output { "empty": {}, "array": [] }
            output({"equal": null == null, "different": [] != {}});""",
            [
                {
                    "name": "卡牌",
                    "none": None,
                    "nested": [
                        {"items": [1, {"name": "卡牌"}, None], "ok": True},
                        False,
                        -2.5,
                        100,
                    ],
                },
                {"empty": {}, "array": []},
                {"equal": True, "different": True},
            ],
        )
        self.output(
            r'output({"text": "\u4f60\u597d\n\t\r\b\f\\\""});',
            [{"text": '你好\n\t\r\b\f\\"'}],
        )

    def test_external_input_and_round_trip(self):
        data = {
            "card": {"power": 8},
            "items": [None, True, "中文"],
            "large": 18446744073709551615,
        }
        self.output(
            "output(input); output(input()); output(input.large);",
            [data, data, data["large"]],
            data,
        )
        self.output('output({"power": input.card.power * 2});', [{"power": 16}], data)
        self.output("output(input);", [[1, None]], [1, None])
        self.output("output(input);", [{}])

    def test_input_declarations(self):
        source = """input { num(count); str(name) {"Card"} bool(active) {true}
                           json(extra) {null} num(double_count) {count * 2} }
            output { num(total) {count} str(title) {name}
                     bool(enabled) {active} json(metadata) {extra}
                     num(doubled) {double_count} }"""
        self.output(
            source,
            [
                {
                    "total": 3,
                    "title": "Card",
                    "enabled": True,
                    "metadata": None,
                    "doubled": 6,
                }
            ],
            {"count": 3},
        )
        self.output(
            source,
            [
                {
                    "total": 0,
                    "title": "",
                    "enabled": False,
                    "metadata": [1],
                    "doubled": 0,
                }
            ],
            {"count": 0, "name": "", "active": False, "extra": [1]},
        )
        self.error(source, "Missing required input field: count")
        self.error(source, "must have type num", {"count": "3"})
        self.error(source, "must have type num", {"count": True})
        self.error(source, "must have type num", {"count": None})
        self.error(source, "require a JSON object", [])
        self.error('input { num(x) {"wrong"} }', "must have type num")
        self.error("input { num(x); num(x); }", "Duplicate input field")
        self.error("input { output({}); }", "only field declarations")

    def test_output_scoping_and_nesting(self):
        self.output(
            """num(x) {10}
            output { num(x) {2} num(y) {x + 1} del(x); }
            output({"outer": x});
            obj("Outer", 1) { num(a) {2}
                output { num(b) {3} }
                obj("Inner", 2) { num(c) {4} }
                num(d) {a + 1}
            }""",
            [
                {"y": 3},
                {"outer": 10},
                {"b": 3},
                {"class": "Inner", "id": 2, "c": 4},
                {"class": "Outer", "id": 1, "a": 2, "d": 3},
            ],
        )
        self.error("output { num(x) {2} } output(x);", "Undefined variable: x")

    def test_loop_control_restores_scopes(self):
        self.output(
            """for(i, 3) {
                num(x) {i}
                if(i == 1) { num(local) {7} continue {} }
                if(i == 3) { break {} }
                del(x); output({"i": i});
            }
            class("AfterLoop") {} obj("AfterLoop", 1) {}""",
            [{"i": 2}, {"class": "AfterLoop", "id": 1}],
        )
        self.error(
            "for(i, 1) { if(true) { num(x){1} continue {} } } output(x);",
            "Undefined variable: x",
        )

    def test_json_errors(self):
        cases = [
            ("output(input.absent);", "Missing JSON field"),
            ('output(input["absent"]);', "Missing JSON field"),
            ("output([1][2]);", "out of range"),
            ("output([1][-1]);", "out of range"),
            ("output([1][0.5]);", "JSON index requires"),
            ("output(1.x);", "requires a JSON object"),
            ("output(input(1));", "takes no arguments"),
            ('output({"x": 1, "x": 2});', "Duplicate JSON key"),
            ('output({"x" 1});', "Expected ':'"),
            ("output([1,]);", "Expected expression"),
            (r'output("\uZZZZ");', "Expected expression"),
        ]
        for source, message in cases:
            with self.subTest(source=source):
                self.error(source, message)

    def test_cli_input_and_output(self):
        self.output(
            "output(input);",
            [{"x": 1}],
            args=["--input", "-", "--pretty"],
            stdin='{"x": 1}',
        )
        self.output("output(input);", [None], args=["--input=-"], stdin="null")
        self.error("output(input);", "parse_error", args=["-i", "-"], stdin='{"x":')
        self.error("output(input);", "parse_error", args=["-i", "-"], stdin="{} {}")
        for args in (
            ["--input"],
            ["--input="],
            ["--output"],
            ["--output="],
            ["--input", "--pretty"],
            ["--unknown"],
        ):
            with self.subTest(args=args):
                result = self.invoke("", args=args)
                self.assertNotEqual(result.returncode, 0)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "result.json"
            result = self.invoke(
                'output({"x": input.x});',
                {"x": 3},
                args=["--output", str(path), "--pretty"],
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(path.read_text()), [{"x": 3}])
            self.error("", "Cannot open input JSON", args=["-i", str(path / "missing")])

    def test_existing_examples(self):
        for path in sorted((ROOT / "examples/in").glob("*.gen")):
            expected = ROOT / "examples/out" / (path.stem + ".json")
            if not expected.exists():
                continue
            with self.subTest(example=path.name):
                result = subprocess.run(
                    [BINARY, str(path)], text=True, capture_output=True, timeout=10
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(
                    json.loads(result.stdout), json.loads(expected.read_text())
                )

    def test_cli_help_and_required_script(self):
        for flag in ("-h", "--help"):
            with self.subTest(flag=flag):
                result = subprocess.run(
                    [BINARY, flag], text=True, capture_output=True, timeout=10
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stderr, "")
                for option in ("script", "--input", "--output", "--pretty", "--debug"):
                    self.assertIn(option, result.stdout)
        result = subprocess.run([BINARY], text=True, capture_output=True, timeout=10)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("script", result.stderr)
        self.assertEqual(result.stdout, "")
        result = self.invoke('output("must not execute");', args=["--help"])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("must not execute", result.stdout)

    def test_cli_option_order_and_paths(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            script = root / "script with spaces.gen"
            payload = root / "input with spaces.json"
            output = root / "output with spaces.json"
            script.write_text("output(input);", encoding="utf-8")
            payload.write_text('{"value": 42}', encoding="utf-8")
            for args in (
                ["-p", "-i", str(payload), "-o", str(output), str(script)],
                ["--input=" + str(payload), str(script), "--output=" + str(output)],
                [str(script), "-i", str(payload), "-o", str(output)],
            ):
                with self.subTest(args=args):
                    if output.exists():
                        output.unlink()
                    result = subprocess.run(
                        [BINARY, *args], text=True, capture_output=True, timeout=10
                    )
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(json.loads(output.read_text()), [{"value": 42}])

            dash_script = root / "-script.gen"
            dash_script.write_text("output(input);", encoding="utf-8")
            result = subprocess.run(
                [BINARY, "--input", "-", "--", dash_script.name],
                cwd=root, input='{"stdin": true}', text=True,
                capture_output=True, timeout=10,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout), [{"stdin": True}])

    def test_cli_rejects_invalid_arguments_before_execution(self):
        for args in (
            ["--unknown"], ["extra.gen"], ["--input"], ["--output"],
            ["--input="], ["--output="], ["-i", ""], ["-o", ""],
            ["--input", "--pretty"], ["--output", "--pretty"],
            ["-i", "-p"], ["-o", "-p"],
        ):
            with self.subTest(args=args):
                result = self.invoke('output("must not execute");', args=args)
                self.assertNotEqual(result.returncode, 0)
                self.assertTrue(result.stderr)
                self.assertEqual(result.stdout, "")

    def test_cli_preserves_file_error_codes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            result = subprocess.run(
                [BINARY, str(root / "missing.gen")],
                text=True, capture_output=True, timeout=10,
            )
            self.assertEqual(result.returncode, 2)
            self.assertIn("Cannot open", result.stderr)
            result = self.invoke("output({});", args=["-o", str(root / "missing" / "out.json")])
            self.assertEqual(result.returncode, 3)
            self.assertIn("Cannot write", result.stderr)
            self.assertEqual(result.stdout, "")

    def debug_ast(self, source, mode="ast", **kwargs):
        result = self.invoke(source, args=["--debug", mode], **kwargs)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertTrue(result.stdout.startswith("=== AST ===\n"))
        return json.loads(result.stdout.split("\n", 1)[1])

    def test_debug_lexer_tokens_positions_and_escaping(self):
        # Deliberately invalid syntax: lexer mode must not invoke the parser.
        result = self.invoke(
            '// comment\nnum(x) { 1e2 + 3 }\n"卡牌\\n\\t\\\"" == true && null [ ]',
            args=["--debug", "lexer"],
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.stdout.splitlines()[1], "line\tcolumn\tkind\ttext")
        rows = [line.split("\t", 3) for line in result.stdout.splitlines()[2:]]
        tokens = [(int(line), kind, json.loads(text)) for line, column, kind, text in rows]
        self.assertEqual(tokens, [
            (2, "KW_NUM", "num"), (2, "LPAREN", "("), (2, "IDENT", "x"),
            (2, "RPAREN", ")"), (2, "LBRACE", "{"), (2, "NUMBER", "1e2"),
            (2, "PLUS", "+"), (2, "NUMBER", "3"), (2, "RBRACE", "}"),
            (3, "STRING", '卡牌\n\t"'), (3, "EQ", "=="), (3, "KW_TRUE", "true"),
            (3, "AND", "&&"), (3, "KW_NULL", "null"), (3, "LBRACKET", "["),
            (3, "RBRACKET", "]"), (3, "END", ""),
        ])
        self.assertEqual([int(row[1]) for row in rows], [
            1, 4, 5, 6, 8, 10, 14, 16, 18,
            1, 12, 15, 20, 23, 28, 30, 31,
        ])

    def test_lexer_position_edges_and_parser_diagnostics(self):
        cases = [
            ("\tfoo\r\n // comment\r\n  12.bar <= -3", [
                (1, 2, "IDENT", "foo"), (3, 3, "NUMBER", "12"),
                (3, 5, "DOT", "."), (3, 6, "IDENT", "bar"),
                (3, 10, "LE", "<="), (3, 13, "MINUS", "-"),
                (3, 14, "NUMBER", "3"), (3, 15, "END", ""),
            ]),
            ('"中文😀" @\n', [
                (1, 1, "STRING", "中文😀"), (1, 7, "UNKNOWN", "@"),
                (2, 1, "END", ""),
            ]),
            ('  "bad\nstring" x', [
                (1, 3, "UNKNOWN", '"bad\nstring"'),
                (2, 9, "IDENT", "x"), (2, 10, "END", ""),
            ]),
            ('\n  "unterminated', [
                (2, 3, "UNKNOWN", '"unterminated'), (2, 16, "END", ""),
            ]),
            ("  1e+ @", [
                (1, 3, "UNKNOWN", "1e+"), (1, 7, "UNKNOWN", "@"),
                (1, 8, "END", ""),
            ]),
        ]
        for source, expected in cases:
            with self.subTest(source=source):
                result = self.invoke(source, args=["--debug", "lexer"])
                self.assertEqual(result.returncode, int(any(t[2] == "UNKNOWN" for t in expected)))
                rows = [row.split("\t", 3) for row in result.stdout.splitlines()[2:]]
                actual = [(int(line), int(column), kind, json.loads(text))
                          for line, column, kind, text in rows]
                self.assertEqual(actual, expected)
        # Both normal parsing and debug parsing report the offending token position.
        for args in ([], ["--debug", "ast"]):
            self.error("num(a) { 1 }\n  a = 2 + * 3", "line 2, column 11", args=args)
            self.error("output(\n  1", "line 2, column 4", args=args)

    def test_debug_ast_precedence_and_no_execution(self):
        source = "\noutput(missing + 2 * -3);"
        tree = self.debug_ast(source)
        self.assertEqual(tree["node"], "Program")
        output = tree["stmts"][0]
        self.assertEqual((output["node"], output["line"]), ("OutputStmt", 2))
        expr = output["expr"]
        self.assertEqual((expr["node"], expr["op"]), ("BinaryExpr", "+"))
        self.assertEqual(expr["lhs"]["name"], "missing")
        self.assertEqual(expr["rhs"]["op"], "*")
        self.assertEqual(expr["rhs"]["lhs"]["value"], 2)
        self.assertEqual(expr["rhs"]["rhs"]["node"], "UnaryExpr")
        self.assertEqual(expr["rhs"]["rhs"]["op"], "-")
        self.assertEqual(expr["rhs"]["rhs"]["rhs"]["value"], 3)

    def test_debug_parser_arithmetic_tree(self):
        result = self.invoke("a + b * c", args=["--debug", "parser"])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, '''=== Parser ===
Program [1:1]
├── ExpressionStatement [1:1]
│   └── E [1:1]
│       ├── T [1:1]
│       │   └── F [1:1]
│       │       └── IDENT "a" [1:1]
│       ├── PLUS "+" [1:3]
│       └── T [1:5]
│           ├── F [1:5]
│           │   └── IDENT "b" [1:5]
│           ├── MUL "*" [1:7]
│           └── F [1:9]
│               └── IDENT "c" [1:9]
└── END "" [1:10]
''')

    def test_parser_grammar_examples_and_token_preservation(self):
        # Every parser-debug invocation validates its full trace against EBNF.
        sources = [path.read_text(encoding="utf-8")
                   for path in sorted((ROOT / "examples/in").glob("*.gen"))
                   if path.name != "lexer_demo.gen"]
        sources += ["", '(((a + b))) * -c; x = !false || a <= b && a != c;',
                    'foo(1, true)[0].name; output(input());',
                    'class("Empty") {} num(x) {} del x; output {}',
                    'if(a) {} elif(b) {} else {} for(i, 1, 3, 1) {}',
                    'break {} continue {}',
                    'output({"x": [null, "中文\\n", -2.5, true]});']
        for source in sources:
            with self.subTest(source=source[:80]):
                result = self.invoke(source, args=["--debug", "parser"])
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertTrue(result.stdout.startswith("=== Parser ===\nProgram"))
                self.assertNotIn("=== AST ===", result.stdout)
                leaves = re.findall(r'([A-Z_]+) (".*") \[(\d+):(\d+)\]$',
                                    result.stdout, re.MULTILINE)
                lexer = self.invoke(source, args=["--debug", "lexer"])
                self.assertEqual(lexer.returncode, 0, lexer.stderr)
                expected = [line.split("\t", 3) for line in lexer.stdout.splitlines()[2:]]
                self.assertEqual([(line, col, kind, json.loads(text))
                                  for kind, text, line, col in leaves],
                                 [(line, col, kind, json.loads(text))
                                  for line, col, kind, text in expected])
        for source in ("a + * b", "output(;", "if(true) {", "@", "num(x) { 1e+ }"):
            with self.subTest(invalid=source):
                result = self.invoke(source, args=["--debug", "parser"])
                ast = self.invoke(source, args=["--debug", "ast"])
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, "")
                self.assertEqual(result.stderr, ast.stderr)

    def test_debug_ast_statement_and_expression_children(self):
        tree = self.debug_ast('''class("Card") { name; power; }
input { num(count); str(title) { "卡牌" } }
num(total) { num(temp) { 1 } temp + 1 }
for(i, 1, count, 2) {
    if(i == 1) { continue { total = total + 1; } }
    elif(!false) { break { del(total); } }
    else { output { bool(ok) { true } } }
    obj("Card", i) { json(data) { {"items": [null, 2.5, input().cards[i]]} } }
}''')
        template, inputs, decl, loop = tree["stmts"]
        self.assertEqual(template["fields"], ["name", "power"])
        self.assertEqual(inputs["node"], "InputStmt")
        self.assertIsNone(inputs["fields"][0]["init"])
        self.assertEqual(inputs["fields"][1]["init"]["value"], "卡牌")
        self.assertIsNone(decl["init"])
        self.assertEqual([s["node"] for s in decl["initBlock"]], ["DeclStmt", "ExprStmt"])
        self.assertEqual(loop["iter"], "i")
        self.assertEqual([a["node"] for a in loop["args"]], ["LiteralExpr", "IdentExpr", "LiteralExpr"])
        branch, obj = loop["body"]
        cont = branch["thenBody"][0]
        self.assertEqual(cont["node"], "ContinueStmt")
        self.assertEqual(cont["body"][0]["node"], "AssignStmt")
        self.assertEqual(cont["body"][0]["name"], "total")
        brk = branch["elifs"][0]["body"][0]
        self.assertEqual(brk["node"], "BreakStmt")
        self.assertEqual(brk["body"][0]["node"], "DelStmt")
        self.assertEqual(brk["body"][0]["name"], "total")
        output = branch["elseBody"][0]
        self.assertIsNone(output["expr"])
        self.assertIs(output["body"][0]["init"]["value"], True)
        self.assertEqual(obj["className"], "Card")
        self.assertEqual(obj["idExpr"]["name"], "i")
        value = obj["body"][0]["init"]
        self.assertEqual((value["node"], value["kind"]), ("JsonExpr", "OBJECT"))
        self.assertEqual(value["fields"][0]["name"], "items")
        nil, number, index = value["fields"][0]["value"]["elements"]
        self.assertEqual(nil["kind"], "NIL")
        self.assertEqual((number["kind"], number["value"]), ("FLOAT", 2.5))
        self.assertEqual(index["node"], "IndexExpr")
        self.assertEqual(index["index"]["name"], "i")
        access = index["target"]
        self.assertEqual((access["node"], access["member"]), ("AccessExpr", "cards"))
        self.assertEqual(access["target"]["node"], "CallExpr")
        self.assertEqual(access["target"]["callee"]["name"], "input")
        self.assertEqual(access["target"]["args"], [])
        call = self.debug_ast("foo(1, true);")["stmts"][0]["expr"]
        self.assertEqual([a["value"] for a in call["args"]], [1, True])

    def test_debug_all_empty_source_and_errors(self):
        result = self.invoke("", args=["--debug=all"])
        self.assertEqual(result.returncode, 0, result.stderr)
        tokens, remaining = result.stdout.split("=== Parser ===\n")
        parser, tree = remaining.split("=== AST ===\n")
        self.assertEqual(parser, 'Program [1:1]\n└── END "" [1:1]\n')
        self.assertIn('1\t1\tEND\t""', tokens)
        self.assertEqual(json.loads(tree), {"node": "Program", "line": 1, "stmts": []})
        for source in ("@ num(x) { 1 }", '"unterminated', "1e+", r'"\uZZZZ"'):
            for mode in ("lexer", "all"):
                with self.subTest(source=source, mode=mode):
                    result = self.invoke(source, args=["--debug", mode])
                    self.assertEqual(result.returncode, 1)
                    self.assertIn("UNKNOWN", result.stdout)
                    self.assertIn("END", result.stdout)
                    self.assertIn("UNKNOWN", result.stderr)
                    self.assertNotIn("=== AST ===", result.stdout)
        self.error("output(;", "Parse error (line 1, column 8)", args=["--debug", "ast"])
        result = self.invoke("output(;", args=["--debug", "all"])
        self.assertEqual(result.returncode, 1)
        self.assertIn("=== Lexer ===", result.stdout)
        self.assertIn("Parse error", result.stderr)

    def test_debug_cli_validation_and_output_file(self):
        for args in (["--debug"], ["--debug="], ["--debug", ""],
                     ["--debug", "unknown"], ["--debug", "--pretty"],
                     ["--debug", "ast", "--debug", "lexer"]):
            with self.subTest(args=args):
                result = self.invoke('output("must not execute");', args=args)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout, "")
                self.assertIn("--debug", result.stderr)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            script, output = root / "script.gen", root / "debug.txt"
            script.write_text("output(input.missing);", encoding="utf-8")
            for mode in ("lexer", "ast", "parser", "all"):
                with self.subTest(mode=mode):
                    result = subprocess.run(
                        [BINARY, "--debug", mode, str(script), "-o", str(output),
                         "-i", str(root / "missing.json")],
                        text=True, capture_output=True, timeout=10, cwd=root,
                    )
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout, "")
                    self.assertIn("===", output.read_text())
            result = self.invoke("", args=["--debug", "ast", "-o", str(root / "missing" / "out")])
            self.assertEqual(result.returncode, 3)
            self.assertIn("Cannot write", result.stderr)


if __name__ == "__main__":
    unittest.main()

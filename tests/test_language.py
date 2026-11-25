"""CLI integration tests. Run: python3 tests/test_language.py <luduscript binary>."""

import json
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
                for option in ("script", "--input", "--output", "--pretty"):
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


if __name__ == "__main__":
    unittest.main()

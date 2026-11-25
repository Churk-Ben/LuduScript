#include "runner.h"
#include <CLI11.hpp>

int main(int argc, char **argv)
{
    CLI::App app{"LuduScript - generate game data as JSON"};
    RunOptions options;
    auto nonEmptyPath = [](const std::string &path) {
        return path.empty() ? "File path must not be empty" : "";
    };
    // CLI11 permits option-like strings as required values. Keep missing-value
    // mistakes from becoming filenames; use ./ for such literal filenames.
    auto filePath = [&app](const std::string &path) -> std::string {
        if (path.empty()) return "File path must not be empty";
        if (path.rfind("--", 0) == 0 ||
            (path.front() == '-' && app.get_option_no_throw(path) != nullptr))
            return "Expected a file path, got option '" + path + "' (use ./ for a literal filename)";
        return {};
    };

    app.add_option("script", options.scriptPath, "Script file to execute")
        ->required()->check(nonEmptyPath);
    app.add_option("-i,--input", options.inputFile, "Input JSON file; '-' reads stdin")
        ->check(filePath);
    app.add_option("-o,--output", options.outputFile, "Output JSON file; defaults to stdout")
        ->check(filePath);
    app.add_flag("-p,--pretty", options.pretty, "Pretty-print JSON output");
    app.add_option("--debug", options.debug,
                   "Inspect lexer, ast (alias: parser), or all; do not execute the script")
        ->check(CLI::IsMember({"lexer", "ast", "parser", "all"}));

    CLI11_PARSE(app, argc, argv);
    return run(options);
}

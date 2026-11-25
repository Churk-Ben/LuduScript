#include "runner.h"
#include "debug.h"
#include "parser.h"
#include "interpreter.h"
#include <iostream>
#include <fstream>
#include <sstream>

int run(const RunOptions &options)
{
    std::ifstream script(options.scriptPath);
    if (!script)
    {
        std::cerr << "Cannot open " << options.scriptPath << std::endl;
        return 2;
    }
    std::stringstream source;
    source << script.rdbuf();
    try
    {
        if (!options.debug.empty())
        {
            std::ofstream file;
            if (!options.outputFile.empty())
            {
                file.open(options.outputFile);
                if (!file)
                {
                    std::cerr << "Cannot write to " << options.outputFile << std::endl;
                    return 3;
                }
            }
            std::ostream &out = options.outputFile.empty() ? std::cout : file;
            const bool valid = dumpDebug(source.str(), options.debug, out);
            out.flush();
            if (!out)
            {
                std::cerr << "Cannot write debug output"
                          << (options.outputFile.empty() ? "" : ": " + options.outputFile) << std::endl;
                return 3;
            }
            if (!valid)
                std::cerr << "Error: Lexer found UNKNOWN tokens; see debug output" << std::endl;
            return valid ? 0 : 1;
        }

        Parser parser(source.str());
        auto program = parser.parseProgram();

        json input = json::object();
        if (!options.inputFile.empty())
        {
            std::stringstream body;
            if (options.inputFile == "-")
                body << std::cin.rdbuf();
            else
            {
                std::ifstream data(options.inputFile);
                if (!data) throw std::runtime_error("Cannot open input JSON: " + options.inputFile);
                body << data.rdbuf();
            }
            input = json::parse(body.str());
        }
        Interpreter interpreter(std::move(input));
        interpreter.execute(program.get());

        // Generate output string
        std::string jsonOutput = interpreter.getOutput(options.pretty);

        // Output to file or console
        if (!options.outputFile.empty())
        {
            std::ofstream ofs(options.outputFile);
            if (!ofs)
            {
                std::cerr << "Cannot write to " << options.outputFile << std::endl;
                return 3;
            }
            ofs << jsonOutput << std::endl;
            if (!ofs)
            {
                std::cerr << "Cannot write to " << options.outputFile << std::endl;
                return 3;
            }
            std::cout << "Output saved to " << options.outputFile << std::endl;
        }
        else
        {
            std::cout << jsonOutput << std::endl;
        }
        return 0;
    }
    catch (const std::exception &ex)
    {
        std::cerr << "Error: " << ex.what() << std::endl;
        return 1;
    }
}

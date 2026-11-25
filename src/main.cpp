#include "parser.h"
#include "interpreter.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>

int main_inner(const std::string &source, bool printPretty, const std::string &outputFile = "",
               const std::string &inputFile = "")
{
    try
    {
        Parser parser(source);
        auto program = parser.parseProgram();

        json input = json::object();
        if (!inputFile.empty())
        {
            std::stringstream body;
            if (inputFile == "-")
                body << std::cin.rdbuf();
            else
            {
                std::ifstream data(inputFile);
                if (!data) throw std::runtime_error("Cannot open input JSON: " + inputFile);
                body << data.rdbuf();
            }
            input = json::parse(body.str());
        }
        Interpreter interpreter(std::move(input));
        interpreter.execute(program.get());

        // Generate output string
        std::string jsonOutput = interpreter.getOutput(printPretty);

        // Output to file or console
        if (!outputFile.empty())
        {
            std::ofstream ofs(outputFile);
            if (!ofs)
            {
                std::cerr << "Cannot write to " << outputFile << std::endl;
                return 3;
            }
            ofs << jsonOutput << std::endl;
            if (!ofs)
            {
                std::cerr << "Cannot write to " << outputFile << std::endl;
                return 3;
            }
            std::cout << "Output saved to " << outputFile << std::endl;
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

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::cerr << "Usage: " << argv[0] << " <script.file> [--pretty] [--input <file.json|->] [--output <file.json>]\n";
        return 1;
    }

    bool pretty = false;
    std::string outputFile = "";
    std::string inputFile;
    std::string path = argv[1];

    // Parse command line arguments
    for (int i = 2; i < argc; i++)
    {
        std::string arg = argv[i];
        if (arg == "--pretty" || arg == "-p")
        {
            pretty = true;
        }
        else if (arg == "--output" || arg == "-o" || arg == "--input" || arg == "-i")
        {
            if (i + 1 >= argc || std::string(argv[i + 1]).empty() ||
                std::string(argv[i + 1]).rfind("--", 0) == 0)
            {
                std::cerr << "Missing file path after " << arg << std::endl;
                return 1;
            }
            (arg == "--input" || arg == "-i" ? inputFile : outputFile) = argv[++i];
        }
        else if (arg.rfind("--output=", 0) == 0 || arg.rfind("--input=", 0) == 0)
        {
            std::string value = arg.substr(arg.find('=') + 1);
            if (value.empty())
            {
                std::cerr << "Missing file path in " << arg << std::endl;
                return 1;
            }
            (arg.rfind("--input=", 0) == 0 ? inputFile : outputFile) = value;
        }
        else
        {
            std::cerr << "Unknown option: " << arg << std::endl;
            return 1;
        }
    }

    std::ifstream ifs(path);
    if (!ifs)
    {
        std::cerr << "Cannot open " << path << std::endl;
        return 2;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    std::string src = ss.str();
    return main_inner(src, pretty, outputFile, inputFile);
}

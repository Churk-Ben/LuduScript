#pragma once

#include <string>

struct RunOptions
{
    std::string scriptPath;
    std::string inputFile;
    std::string outputFile;
    std::string debug;
    bool pretty = false;
};

int run(const RunOptions &options);

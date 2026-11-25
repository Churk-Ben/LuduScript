#pragma once

#include <iosfwd>
#include <string>

// Dump the requested analysis stages without executing the program.
// Returns false for invalid tokens; parser errors are propagated to the runner.
bool dumpDebug(const std::string &source, const std::string &mode, std::ostream &out);

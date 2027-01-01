//---------------------------------------------------------------------------
// Record of what game scripts ask for and the engine does not implement
//---------------------------------------------------------------------------
#pragma once

#include <filesystem>
#include <string>
#include <vector>

// kind: "plugin", "member", "function" or "textcode". Strings are UTF-8.
// Each kind + owner + name is recorded once per session. Never throws.
// provides: the members a missing plugin would have added, when known. They
// tell a plugin that is only loaded from one that is used.
void TVPReportMissing(const char *kind, const std::string &name,
                      const std::string &owner = {}, bool optional = false,
                      const std::vector<std::string> &provides = {});

// Gives the script position of the current call; false when there is none.
using TVPScriptLocator = bool (*)(std::string &script, int &line);
void TVPSetScriptLocator(TVPScriptLocator locator);

// Called when file logging starts: recreates krkr.missing.jsonl in a directory
// not used before and writes what was recorded so far.
void TVPStartMissingReport(const std::filesystem::path &directory);

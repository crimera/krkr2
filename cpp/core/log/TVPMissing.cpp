#include "TVPMissing.h"
#include "TVPFileLog.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <mutex>
#include <set>
#include <vector>

namespace {
    namespace fs = std::filesystem;
    constexpr size_t maxItems = 500;

    struct MissingReport {
        std::mutex mutex;
        std::set<std::string> keys;
        std::vector<std::string> lines;
        fs::path path;
        TVPScriptLocator locator = nullptr;
    };
    MissingReport &state() {
        static MissingReport report;
        return report;
    }

    void write(const fs::path &path, const std::string &text,
               std::ios::openmode mode) {
        std::error_code error;
        const auto status = fs::symlink_status(path, error);
        if(fs::is_symlink(status) ||
           (fs::exists(status) && !fs::is_regular_file(status)))
            return;
        std::ofstream file(path, std::ios::binary | mode);
        file << text;
    }
} // namespace

void TVPSetScriptLocator(TVPScriptLocator locator) {
    auto &report = state();
    std::lock_guard lock(report.mutex);
    report.locator = locator;
}

void TVPStartMissingReport(const fs::path &directory) {
    try {
        auto &report = state();
        std::lock_guard lock(report.mutex);
        const auto path = directory / "krkr.missing.jsonl";
        if(path == report.path)
            return;
        report.path = path;
        std::string text;
        for(const auto &line : report.lines)
            text += line;
        write(path, text, std::ios::trunc);
    } catch(...) {
    }
}

void TVPReportMissing(const char *kind, const std::string &name,
                      const std::string &owner, bool optional,
                      const std::vector<std::string> &provides) {
    try {
        std::string message;
        {
            auto &report = state();
            std::lock_guard lock(report.mutex);
            if(report.keys.size() >= maxItems)
                return;
            std::string key = kind;
            key.append(1, '\0').append(owner).append(1, '\0').append(name);
            if(!report.keys.insert(std::move(key)).second)
                return;

            nlohmann::ordered_json item{ { "kind", kind }, { "name", name } };
            message = "Missing feature: ";
            message += kind;
            message += ' ';
            if(!owner.empty()) {
                item["owner"] = owner;
                message += owner + '.';
            }
            message += name;
            std::string script;
            int line = 0;
            if(report.locator && report.locator(script, line) &&
               !script.empty()) {
                item["script"] = script;
                message += " (" + script;
                if(line > 0) {
                    item["line"] = line;
                    message += ':' + std::to_string(line);
                }
                message += ')';
            }
            item["optional"] = optional;
            if(!provides.empty())
                item["provides"] = provides;
            report.lines.push_back(
                item.dump(-1, ' ', false,
                          nlohmann::json::error_handler_t::replace) +
                '\n');
            if(!report.path.empty() && TVPIsFileLogEnabled())
                write(report.path, report.lines.back(), std::ios::app);
        }
        G_CoreLog.warn(message);
    } catch(...) {
    }
}

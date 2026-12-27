#include <algorithm>
#include <mutex>
#include <vector>
#include "diagnostics.h"

namespace {

std::mutex diagnostics_mutex;
std::vector<diagnostic> diagnostics;

}

void record_diagnostic(const std::string& component, const std::string& message)
{
    std::lock_guard<std::mutex> lock(diagnostics_mutex);
    for (auto& entry : diagnostics) {
        if (entry.component == component) {
            entry.message = message;
            return;
        }
    }
    diagnostics.push_back({component, message});
}

void clear_diagnostic(const std::string& component)
{
    std::lock_guard<std::mutex> lock(diagnostics_mutex);
    diagnostics.erase(std::remove_if(diagnostics.begin(), diagnostics.end(),
                                     [&](const diagnostic& entry) { return entry.component == component; }),
                      diagnostics.end());
}

std::vector<diagnostic> current_diagnostics()
{
    std::lock_guard<std::mutex> lock(diagnostics_mutex);
    return diagnostics;
}

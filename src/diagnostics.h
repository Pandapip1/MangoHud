#pragma once
#ifndef MANGOHUD_DIAGNOSTICS_H
#define MANGOHUD_DIAGNOSTICS_H

#include <string>
#include <vector>
#include <spdlog/spdlog.h>

struct diagnostic {
    std::string component;
    std::string message;
};

void record_diagnostic(const std::string& component, const std::string& message);
void clear_diagnostic(const std::string& component);
std::vector<diagnostic> current_diagnostics();

template <typename... Args>
void report_failure(const std::string& component, spdlog::format_string_t<Args...> format, Args&&... args)
{
    const std::string message = fmt::format(format, std::forward<Args>(args)...);
    SPDLOG_ERROR("{}: {}", component, message);
    record_diagnostic(component, message);
}

#endif

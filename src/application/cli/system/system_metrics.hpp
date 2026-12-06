#pragma once
#include <string>
#include <vector>
namespace jls::terminal { class TerminalBackend; }
namespace jls::system {
// Reports are collected on demand; no telemetry thread runs at shell startup.
int reportMetrics(const std::vector<std::string>& arguments, terminal::TerminalBackend* input);
}

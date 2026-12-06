#pragma once

// Application exit status belongs to an execution, not to arbitrary Number
// expressions. Nested executions and tests restore the caller's state.
namespace jls::execution {
inline thread_local int applicationExitCode = 0;
struct ExitStatusScope {
    int previous = applicationExitCode;
    ExitStatusScope() { applicationExitCode = 0; }
    ~ExitStatusScope() { applicationExitCode = previous; }
    ExitStatusScope(const ExitStatusScope&) = delete;
    ExitStatusScope& operator=(const ExitStatusScope&) = delete;
};
}

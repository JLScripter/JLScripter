#pragma once

enum class CliExitCode : int
{
    Success = 0,
    Failure = 1,
    Usage = 2,
    Interrupted = 130
};

constexpr int cliExit(CliExitCode code) noexcept
{
    return static_cast<int>(code);
}

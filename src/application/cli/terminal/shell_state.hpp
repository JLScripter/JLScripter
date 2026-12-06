#pragma once
namespace jls::terminal {
enum class ShellState { Ready, Busy, WaitingInput, AI, Watch, Error };
inline ShellState& sessionState() { static thread_local ShellState value=ShellState::Ready; return value; }
inline const char* stateName() {
    switch(sessionState()) {
        case ShellState::Ready:return "READY";
        case ShellState::Busy:return "BUSY";
        case ShellState::WaitingInput:return "WAITING_INPUT";
        case ShellState::AI:return "AI";
        case ShellState::Watch:return "WATCH";
        case ShellState::Error:return "ERROR";
    }
    return "ERROR";
}
class ShellActivity {
    ShellState previous;
public:
    explicit ShellActivity(ShellState state):previous(sessionState()){sessionState()=state;}
    ~ShellActivity(){sessionState()=previous;}
    ShellActivity(const ShellActivity&)=delete;
    ShellActivity& operator=(const ShellActivity&)=delete;
};
}

#include "mcr/platform/process.hpp"

#include "mcr/platform/files.hpp"

#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace mcr::platform {
namespace {

#ifdef _WIN32
// The inverse of CommandLineToArgvW.
void append_argument(std::wstring &line, const std::wstring &argument) {
    if (!line.empty())
        line += L' ';
    if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        line += argument;
        return;
    }
    line += L'"';
    std::size_t backslashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }
        line.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
        backslashes = 0;
        line += c;
    }
    line.append(backslashes * 2, L'\\');
    line += L'"';
}
#else
int exit_code(int status) {
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
#endif

} // namespace

Process Process::start(const ProcessOptions &options) {
    Process result;
#ifdef _WIN32
    // Children inherit this. A broken program then ends at once instead of
    // waiting behind a system message, and its starter can say what happened.
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
                 SEM_NOOPENFILEERRORBOX);
    std::wstring line;
    append_argument(line, options.program.wstring());
    for (const auto &argument : options.arguments)
        append_argument(line, from_utf8(argument).wstring());
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    const auto target = options.output.empty() ? std::wstring(L"NUL") : options.output.wstring();
    const HANDLE output = CreateFileW(
        target.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
        options.output.empty() ? OPEN_EXISTING : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE)
        throw FileError("could not open", options.output,
                        {static_cast<int>(GetLastError()), std::system_category()});
    // Only this handle is inherited, so the child cannot hold a lock or a
    // download open.
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> storage(size);
    const auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE inherited[] = {output};
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = output;
    startup.StartupInfo.hStdError = output;
    startup.lpAttributeList = attributes;
    PROCESS_INFORMATION process{};
    bool started = InitializeProcThreadAttributeList(attributes, 1, 0, &size) &&
                   UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                             inherited, sizeof(inherited), nullptr, nullptr);
    if (started)
        started = CreateProcessW(options.program.c_str(), line.data(), nullptr, nullptr, TRUE,
                                 EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, nullptr,
                                 options.directory.empty() ? nullptr : options.directory.c_str(),
                                 &startup.StartupInfo, &process);
    const auto code = GetLastError();
    DeleteProcThreadAttributeList(attributes);
    CloseHandle(output);
    if (!started)
        throw FileError("could not start", options.program,
                        {static_cast<int>(code), std::system_category()});
    CloseHandle(process.hThread);
    result.handle_ = reinterpret_cast<std::intptr_t>(process.hProcess);
    result.id_ = process.dwProcessId;
#elif defined(__ANDROID__)
    // No launcher there, and the headless build's API level has no posix_spawn.
    throw FileError("could not start", options.program,
                    std::make_error_code(std::errc::function_not_supported));
#else
    std::vector<std::string> text{options.program.string()};
    text.insert(text.end(), options.arguments.begin(), options.arguments.end());
    std::vector<char *> arguments;
    for (auto &argument : text)
        arguments.push_back(argument.data());
    arguments.push_back(nullptr);
    const std::string output = options.output.empty() ? "/dev/null" : options.output.string();
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    posix_spawn_file_actions_init(&actions);
    posix_spawnattr_init(&attributes);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 1, output.c_str(), O_WRONLY | O_CREAT | O_TRUNC,
                                     0600);
    posix_spawn_file_actions_adddup2(&actions, 1, 2);
#ifdef __GLIBC__
    // Inherit nothing else: a descriptor could keep a lock held.
    posix_spawn_file_actions_addclosefrom_np(&actions, 3);
#endif
    if (!options.directory.empty())
        posix_spawn_file_actions_addchdir_np(&actions, options.directory.c_str());
    // A session of its own survives the launcher and its terminal.
    short flags = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#ifdef POSIX_SPAWN_SETSID
    flags |= POSIX_SPAWN_SETSID;
#endif
    sigset_t none, defaults;
    sigemptyset(&none);
    sigemptyset(&defaults);
    sigaddset(&defaults, SIGPIPE);
    posix_spawnattr_setsigmask(&attributes, &none);
    posix_spawnattr_setsigdefault(&attributes, &defaults);
    posix_spawnattr_setflags(&attributes, flags);
    pid_t child = 0;
    const int code =
        ::posix_spawn(&child, text[0].c_str(), &actions, &attributes, arguments.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    if (code != 0)
        throw FileError("could not start", options.program, {code, std::generic_category()});
    result.handle_ = child;
    result.id_ = static_cast<unsigned long>(child);
#endif
    return result;
}

Process::Process(Process &&other) noexcept
    : handle_(std::exchange(other.handle_, 0)), id_(std::exchange(other.id_, 0)),
      code_(other.code_) {}

Process &Process::operator=(Process &&other) noexcept {
    std::swap(handle_, other.handle_);
    std::swap(id_, other.id_);
    std::swap(code_, other.code_);
    return *this;
}

Process::~Process() {
#ifdef _WIN32
    if (handle_)
        CloseHandle(reinterpret_cast<HANDLE>(handle_));
#else
    (void)poll(); // reap it if it already ended
#endif
}

std::optional<int> Process::poll() {
    if (code_ || !handle_)
        return code_;
#ifdef _WIN32
    const auto process = reinterpret_cast<HANDLE>(handle_);
    if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
        DWORD code = 1;
        (void)GetExitCodeProcess(process, &code);
        code_ = static_cast<int>(code);
    }
#else
    int status = 0;
    const auto ended = ::waitpid(static_cast<pid_t>(handle_), &status, WNOHANG);
    if (ended == static_cast<pid_t>(handle_))
        code_ = exit_code(status);
    else if (ended < 0 && errno == ECHILD)
        code_ = 1;
#endif
    return code_;
}

std::optional<int> Process::wait_for(std::chrono::milliseconds limit) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!poll() && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return code_;
}

void Process::stop() {
    if (poll() || !handle_)
        return;
#ifdef _WIN32
    const auto close = [](HWND window, LPARAM id) -> BOOL {
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (owner == static_cast<DWORD>(id))
            PostMessageW(window, WM_CLOSE, 0, 0);
        return TRUE;
    };
    EnumWindows(close, static_cast<LPARAM>(id_));
#else
    (void)::kill(static_cast<pid_t>(handle_), SIGTERM);
#endif
    if (!wait_for(std::chrono::seconds(1)))
        kill();
}

void Process::kill() {
    if (poll() || !handle_)
        return;
#ifdef _WIN32
    (void)TerminateProcess(reinterpret_cast<HANDLE>(handle_), 1);
#else
    (void)::kill(static_cast<pid_t>(handle_), SIGKILL);
#endif
    (void)wait_for(std::chrono::seconds(5));
}

} // namespace mcr::platform

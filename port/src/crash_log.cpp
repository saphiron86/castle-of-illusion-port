#include "crash_log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <fcntl.h>
#include <intrin.h>
#include <io.h>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/utsname.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>
#ifdef __ANDROID__
#include <android/log.h>
#include <sys/system_properties.h>
#endif
#if defined(__x86_64__)
#include <cpuid.h>
#endif
#endif

#include "settings.h"
#include "update_check.h"

namespace {

// Fixed buffers: the crash handler allocates nothing.
constexpr size_t kTailSize = 16384;
constexpr size_t kLogLimit = 4 << 20;               // a log file's size at most
char g_tail[kTailSize];                             // the log's end, a ring
std::atomic<size_t> g_tail_at{0};                   // characters ever written to it
char g_info[8192];                                  // the report's system information
char g_crash_path[1024];
#ifdef _WIN32
wchar_t g_crash_path_w[1024];
#endif
std::string g_home;
std::mutex g_mutex;
FILE* g_file = nullptr;
size_t g_logged = 0;
std::chrono::steady_clock::time_point g_start;
bool g_crashed_last_time = false;
std::atomic<bool> g_reported{false};

// The home folder's path in `line` as ~ (either kind of slash on Windows).
void hide_home(std::string& line)
{
    if (g_home.size() < 4)                          // ("/", "C:\": nothing to hide)
        return;
    const auto same = [](char a, char b) {
#ifdef _WIN32
        const auto fold = [](char c) { return c == '\\' ? '/' : (char)std::tolower((unsigned char)c); };
        return fold(a) == fold(b);
#else
        return a == b;
#endif
    };
    for (size_t from = 0;;) {
        const auto it = std::search(line.begin() + from, line.end(), g_home.begin(), g_home.end(), same);
        if (it == line.end())
            return;
        from = it - line.begin();
        line.replace(from, g_home.size(), "~");
        from++;
    }
}

// One line of the log: to the file, and to the ring for a crash report.
void log_line(std::string line)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_file)
        return;
    hide_home(line);
    char time[32];
    std::snprintf(time, sizeof(time), "[%9.3f] ",
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count());
    line = time + line + "\n";
    size_t at = g_tail_at;
    for (char c : line)
        g_tail[at++ % kTailSize] = c;
    g_tail_at = at;
    if (g_logged < kLogLimit) {
        std::fwrite(line.data(), 1, line.size(), g_file);
        std::fflush(g_file);
        g_logged += line.size();
    }
}

// Printed text, cut into lines.
struct Lines {
    std::string line;
    void add(const char* text, size_t size)
    {
        for (size_t i = 0; i < size; i++) {
            if (text[i] == '\n' || line.size() >= 4000) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
#ifdef __ANDROID__
                __android_log_write(ANDROID_LOG_INFO, "COI", line.c_str());
#endif
                log_line(std::move(line));
                line.clear();
            }
            if (text[i] != '\n')
                line += text[i];
        }
    }
};

#if defined(_WIN32) || defined(__ANDROID__)
// stdout and stderr through a pipe, which a thread reads: on Windows also passing them on to
// where they went, on Android (which drops them) to the system's log (adb logcat -s COI).
int g_echo[2] = {-1, -1};

void capture()
{
    for (int n = 0; n < 2; n++) {
        FILE* stream = n ? stderr : stdout;
        int fds[2];
#ifdef _WIN32
        if (_fileno(stream) < 0) {                  // a GUI program's: no file at all
            if (!std::freopen("NUL", "w", stream))
                continue;
        } else {
            g_echo[n] = _dup(_fileno(stream));
        }
        if (_pipe(fds, 4096, _O_BINARY | _O_NOINHERIT) != 0)
            continue;
        std::setvbuf(stream, nullptr, _IONBF, 0);
        _dup2(fds[1], _fileno(stream));
        _close(fds[1]);
#else
        if (pipe2(fds, O_CLOEXEC) != 0)
            continue;
        std::setvbuf(stream, nullptr, n ? _IONBF : _IOLBF, 0);
        dup2(fds[1], fileno(stream));
        close(fds[1]);
#endif
        std::thread([fd = fds[0], echo = g_echo[n]] {
            Lines lines;
            char buffer[1024];
#ifdef _WIN32
            for (int size; (size = _read(fd, buffer, sizeof(buffer))) > 0;) {
                if (echo >= 0)
                    _write(echo, buffer, size);
                lines.add(buffer, size);
            }
#else
            (void)echo;
            for (ssize_t size; (size = read(fd, buffer, sizeof(buffer))) > 0;)
                lines.add(buffer, size);
#endif
        }).detach();
    }
}

// What is printed so far, read.
void drain()
{
    std::fflush(stdout);
    std::fflush(stderr);
    SDL_Delay(50);
}
#else
// glibc: stdout and stderr replaced by streams that pass text on to the real ones and to the
// log. (No pipe: a program the game opens, as the browser for an update, would keep it as its
// own output, and end when it printed something after the game did.)
Lines* g_lines = nullptr;                           // (never freed: printed to until the very end)

ssize_t write_out(void* which, const char* text, size_t size)
{
    const int n = (int)(intptr_t)which;
    for (size_t done = 0; done < size;) {
        const ssize_t w = ::write(n + 1, text + done, size - done);
        if (w <= 0)
            break;                                  // (nowhere to show it: the log still has it)
        done += w;
    }
    g_lines[n].add(text, size);
    return size;
}

void capture()
{
    g_lines = new Lines[2];
    for (int n = 0; n < 2; n++) {
        std::fflush(n ? stderr : stdout);
        cookie_io_functions_t io = {};
        io.write = write_out;
        FILE* stream = fopencookie((void*)(intptr_t)n, "w", io);
        if (!stream)
            continue;
        std::setvbuf(stream, nullptr, _IOLBF, 1024);
        (n ? stderr : stdout) = stream;
    }
}

void drain()
{
    std::fflush(stdout);
    std::fflush(stderr);
}
#endif

// ---- the crash report ----

#ifdef _WIN32
HANDLE g_out = INVALID_HANDLE_VALUE;
void put(const char* text, size_t size)
{
    DWORD n;
    WriteFile(g_out, text, (DWORD)size, &n, nullptr);
}
#else
int g_out = -1;
void put(const char* text, size_t size)
{
    const ssize_t n = ::write(g_out, text, size);
    (void)n;
}
#endif
void put(const char* text) { put(text, std::strlen(text)); }

void putf(const char* format, ...)
{
    static char buffer[1024];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n > 0)
        put(buffer, std::min((size_t)n, sizeof(buffer) - 1));
}

// An address, as its module's file name and the offset in it (what the linker's map or
// addr2line need); false outside every module (the translated game code).
bool put_address(uintptr_t address, const char* prefix)
{
#ifdef _WIN32
    void* base = nullptr;
    if (!RtlPcToFileHeader((void*)address, &base) || !base) {
        putf("%s%016llx (no module: translated game code?)\r\n", prefix, (unsigned long long)address);
        return false;
    }
    char path[512] = "";
    GetModuleFileNameA((HMODULE)base, path, sizeof(path));
    const char* name = std::strrchr(path, '\\');
    putf("%s%s+0x%llx\r\n", prefix, name ? name + 1 : path, (unsigned long long)(address - (uintptr_t)base));
    return true;
#elif !defined(__ANDROID__)
    // (/proc/self/maps: dladdr waits for the loader's lock, which a thread that unloads a
    // driver as the game exits holds. The module's start is its first mapping.)
    static char text[4096], line[512], module[512];
    uintptr_t base = 0;
    bool found = false;
    module[0] = 0;
    const int maps = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    size_t length = 0;
    for (ssize_t n; maps >= 0 && !found && (n = read(maps, text, sizeof(text))) > 0;)
        for (ssize_t i = 0; i < n && !found; i++) {
            if (text[i] != '\n') {
                if (length < sizeof(line) - 1)
                    line[length++] = text[i];
                continue;
            }
            line[length] = 0;
            length = 0;
            unsigned long begin = 0, end = 0;
            if (std::sscanf(line, "%lx-%lx", &begin, &end) != 2)
                continue;
            const char* path = std::strchr(line, '/');
            if (path && std::strcmp(path, module) != 0) {
                std::snprintf(module, sizeof(module), "%s", path);
                base = begin;
            }
            found = path && address >= begin && address < end;
        }
    if (maps >= 0)
        close(maps);
    if (!found) {
        putf("%s%016llx (no module: translated game code?)\n", prefix, (unsigned long long)address);
        return false;
    }
    const char* name = std::strrchr(module, '/');
    putf("%s%s+0x%llx\n", prefix, name ? name + 1 : module, (unsigned long long)(address - base));
    return true;
#else
    Dl_info info;
    if (!dladdr((void*)address, &info) || !info.dli_fname) {
        putf("%s%016llx (no module: translated game code?)\n", prefix, (unsigned long long)address);
        return false;
    }
    const char* name = std::strrchr(info.dli_fname, '/');
    putf("%s%s+0x%llx", prefix, name ? name + 1 : info.dli_fname,
         (unsigned long long)(address - (uintptr_t)info.dli_fbase));
    if (info.dli_sname)
        putf(" (%s)", info.dli_sname);
    put("\n");
    return true;
#endif
}

#ifdef _WIN32
#define NL "\r\n"
#else
#define NL "\n"
#endif

// Opens crash.txt and writes its start; false if a crash has been reported already.
bool report_begin(const char* what)
{
    if (g_reported.exchange(true) || !g_crash_path[0])
        return false;
#if defined(_WIN32) || defined(__ANDROID__)
    SDL_Delay(50);                                  // (for the threads to read what was printed)
#endif
#ifdef _WIN32
    g_out = CreateFileW(g_crash_path_w, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_out == INVALID_HANDLE_VALUE)
        return false;
#else
    g_out = open(g_crash_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (g_out < 0)
        return false;
#endif
    putf("Castle of Illusion %s crashed, %.1f s after it started" NL, app_version(),
         std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count());
    putf("%s" NL, what);
    return true;
}

void report_rest()
{
    put(NL "--- System ---" NL);
    put(g_info);
    put(NL "--- The log's end ---" NL);
    const size_t end = g_tail_at;
    const size_t size = std::min(end, kTailSize);
    for (size_t at = end - size; at < end;) {
        const size_t n = std::min(end - at, kTailSize - at % kTailSize);
        put(g_tail + at % kTailSize, n);
        at += n;
    }
}

#ifdef _WIN32
DWORD g_main_thread;

void report_stack(const CONTEXT& from)
{
    put(NL "--- Stack ---" NL);
    CONTEXT c = from;
    bool lost = false;
    for (int i = 0; i < 48 && c.Rip; i++) {
        if (!put_address(c.Rip, "  ")) {
            lost = true;                            // translated code has no unwind information
            break;
        }
        DWORD64 base;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (f) {
            void* data;
            DWORD64 frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
        } else {                                    // a leaf function
            DWORD64 back = 0;
            SIZE_T n;
            if (!ReadProcessMemory(GetCurrentProcess(), (void*)c.Rsp, &back, sizeof(back), &n))
                break;
            c.Rip = back;
            c.Rsp += 8;
        }
    }
    if (!lost)
        return;
    put("  ... the program's addresses further down the stack:" NL);
    int found = 0;
    for (DWORD64 sp = c.Rsp & ~7ull; found < 24 && sp < c.Rsp + 65536; sp += 8) {
        DWORD64 value = 0;
        SIZE_T n;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)sp, &value, sizeof(value), &n))
            break;
        void* base = nullptr;
        DWORD64 image;
        if (RtlPcToFileHeader((void*)value, &base) && base == GetModuleHandleW(nullptr)
            && RtlLookupFunctionEntry(value, &image, nullptr)) {
            put_address(value, "  ? ");
            found++;
        }
    }
}

const char* exception_name(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "Access violation";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "Illegal instruction";
    case EXCEPTION_PRIV_INSTRUCTION: return "Privileged instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "Division by zero";
    case EXCEPTION_STACK_OVERFLOW: return "Stack overflow";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "Misaligned access";
    case EXCEPTION_IN_PAGE_ERROR: return "Page could not be read";
    case 0xE06D7363: return "Uncaught C++ exception";
    default: return "Exception";
    }
}

void report(EXCEPTION_POINTERS* e)
{
    static char what[160];
    const EXCEPTION_RECORD& r = *e->ExceptionRecord;
    std::snprintf(what, sizeof(what), "%s (%08lX) on thread %lu%s", exception_name(r.ExceptionCode), r.ExceptionCode,
                  GetCurrentThreadId(), GetCurrentThreadId() == g_main_thread ? " (main)" : "");
    if (!report_begin(what))
        return;
    if ((r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && r.NumberParameters >= 2)
        putf("%s address %016llx" NL,
             r.ExceptionInformation[0] == 0 ? "Reading" : r.ExceptionInformation[0] == 1 ? "Writing" : "Running",
             (unsigned long long)r.ExceptionInformation[1]);
    const CONTEXT& c = *e->ContextRecord;
    putf("rax %016llx rbx %016llx rcx %016llx rdx %016llx" NL, c.Rax, c.Rbx, c.Rcx, c.Rdx);
    putf("rsi %016llx rdi %016llx rbp %016llx rsp %016llx" NL, c.Rsi, c.Rdi, c.Rbp, c.Rsp);
    putf("r8  %016llx r9  %016llx r10 %016llx r11 %016llx" NL, c.R8, c.R9, c.R10, c.R11);
    putf("r12 %016llx r13 %016llx r14 %016llx r15 %016llx rip %016llx" NL, c.R12, c.R13, c.R14, c.R15, c.Rip);
    report_stack(c);
    report_rest();
    CloseHandle(g_out);
}

LONG WINAPI unhandled(EXCEPTION_POINTERS* e)
{
    report(e);
    return EXCEPTION_CONTINUE_SEARCH;               // and Windows' own error reporting
}

// Called first, for every exception. A fault in the program itself or (main thread) in the
// translated game code is reported at once: Windows can't look past translated code for a
// handler, so `unhandled` might not be called. Others (a driver's, which it may handle) are left.
LONG WINAPI first_chance(EXCEPTION_POINTERS* e)
{
    switch (e->ExceptionRecord->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_STACK_OVERFLOW: {
        void* base = nullptr;
        RtlPcToFileHeader((void*)e->ContextRecord->Rip, &base);
        if (base ? base == GetModuleHandleW(nullptr) : GetCurrentThreadId() == g_main_thread)
            report(e);
        break;
    }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void aborted(int)
{
    if (report_begin("Aborted")) {
        CONTEXT c;
        RtlCaptureContext(&c);
        report_stack(c);
        report_rest();
        CloseHandle(g_out);
    }
    std::_Exit(3);
}

void install_handlers()
{
    g_main_thread = GetCurrentThreadId();
    ULONG guarantee = 65536;                        // (stack kept for the handler after a stack overflow)
    SetThreadStackGuarantee(&guarantee);
    AddVectoredExceptionHandler(1, first_chance);
    SetUnhandledExceptionFilter(unhandled);
    std::signal(SIGABRT, aborted);
}
#else
constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
pid_t g_main_thread;                                // main's (on Android SDL's, not the process's first)
struct sigaction g_before[std::size(kSignals)];

// The program's code (its executable segment), to tell code addresses on the stack from others.
uintptr_t g_code_begin = 0, g_code_end = 0;

int find_code(dl_phdr_info* info, size_t, void*)
{
    const uintptr_t here = (uintptr_t)&put_address;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& p = info->dlpi_phdr[i];
        const uintptr_t begin = info->dlpi_addr + p.p_vaddr, end = begin + p.p_memsz;
        if (p.p_type == PT_LOAD && (p.p_flags & PF_X) && here >= begin && here < end) {
            g_code_begin = begin;
            g_code_end = end;
            return 1;
        }
    }
    return 0;
}

struct Unwind {
    int count = 0;
};

_Unwind_Reason_Code unwind_frame(_Unwind_Context* context, void* arg)
{
    Unwind& u = *static_cast<Unwind*>(arg);
    const uintptr_t pc = _Unwind_GetIP(context);
    if (pc)
        put_address(pc, "  ");
    return ++u.count < 48 ? _URC_NO_REASON : _URC_END_OF_STACK;
}

void on_signal(int signal, siginfo_t* info, void* context)
{
    static char what[160];
    const char* name = signal == SIGSEGV ? "Segmentation fault" : signal == SIGBUS ? "Bus error"
                     : signal == SIGILL ? "Illegal instruction" : signal == SIGFPE ? "Arithmetic error" : "Aborted";
    std::snprintf(what, sizeof(what), "%s (signal %d, code %d) on thread %d%s", name, signal, info->si_code,
                  (int)syscall(SYS_gettid), (pid_t)syscall(SYS_gettid) == g_main_thread ? " (main)" : "");
    // A report that gets stuck (the crash left a lock held) ends the game all the same.
    std::signal(SIGALRM, SIG_DFL);
    sigset_t alarm_signal;
    sigemptyset(&alarm_signal);
    sigaddset(&alarm_signal, SIGALRM);
    pthread_sigmask(SIG_UNBLOCK, &alarm_signal, nullptr);
    alarm(10);
    if (report_begin(what)) {
        if (signal != SIGABRT)
            putf("Address %016llx\n", (unsigned long long)(uintptr_t)info->si_addr);
        const ucontext_t& c = *static_cast<ucontext_t*>(context);
#if defined(__x86_64__)
        const uintptr_t pc = c.uc_mcontext.gregs[REG_RIP], sp = c.uc_mcontext.gregs[REG_RSP];
#elif defined(__aarch64__)
        const uintptr_t pc = c.uc_mcontext.pc, sp = c.uc_mcontext.sp;
#else
        const uintptr_t pc = 0, sp = 0;
        (void)c;
#endif
        if (pc) {
            put("\n--- Where ---\n");
            put_address(pc, "  ");
#if defined(__aarch64__)
            put_address(c.uc_mcontext.regs[30], "  from ");
#endif
        }
        // The program's addresses on the stack, which also show past the translated code (it has
        // no unwind information). The unwinding comes last: it may fault in a broken stack.
        put("\n--- The program's addresses on the stack ---\n");
        int found = 0;
        if (sp) {
            for (uintptr_t at = sp & ~(uintptr_t)7; found < 24 && at < sp + 65536; at += 8) {
                uintptr_t value = 0;
                iovec to = {&value, sizeof(value)}, from = {(void*)at, sizeof(value)};
                if (process_vm_readv(getpid(), &to, 1, &from, 1, 0) != sizeof(value))
                    break;
                if (value >= g_code_begin && value < g_code_end) {
                    put_address(value, "  ? ");
                    found++;
                }
            }
        }
        report_rest();
        put("\n--- Stack ---\n");
        Unwind u;
        _Unwind_Backtrace(unwind_frame, &u);
        close(g_out);
    }
    alarm(0);
    // What was there before (Android's own crash report), or the default.
    for (size_t i = 0; i < std::size(kSignals); i++)
        if (kSignals[i] == signal)
            sigaction(signal, &g_before[i], nullptr);
    if (info->si_code <= 0 || signal == SIGABRT)    // sent, not a fault that comes again on return
        raise(signal);
}

void install_handlers()
{
    g_main_thread = (pid_t)syscall(SYS_gettid);
    dl_iterate_phdr(find_code, nullptr);
    static char stack[65536];                       // (after a stack overflow, the main thread's own is full)
    stack_t alternate = {};
    alternate.ss_sp = stack;
    alternate.ss_size = sizeof(stack);
    stack_t now = {};
    if (sigaltstack(nullptr, &now) == 0 && (now.ss_flags & SS_DISABLE))     // (Android's threads have one)
        sigaltstack(&alternate, nullptr);
    for (size_t i = 0; i < std::size(kSignals); i++) {
        struct sigaction action = {};
        action.sa_sigaction = on_signal;
        action.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigemptyset(&action.sa_mask);
        sigaction(kSignals[i], &action, &g_before[i]);
    }
}
#endif

std::filesystem::path as_path(const std::string& utf8)
{
    return std::filesystem::u8path(utf8);
}

std::string read_file(const std::string& path)
{
    std::ifstream file(as_path(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string cpu_name()
{
#if defined(_M_X64) || defined(__x86_64__)
    unsigned r[12] = {};
    for (unsigned i = 0; i < 3; i++) {
#ifdef _WIN32
        __cpuid(reinterpret_cast<int*>(r + i * 4), (int)(0x80000002u + i));
#else
        __get_cpuid(0x80000002u + i, r + i * 4, r + i * 4 + 1, r + i * 4 + 2, r + i * 4 + 3);
#endif
    }
    std::string name(reinterpret_cast<const char*>(r), sizeof(r));
    name.erase(std::min(name.find('\0'), name.size()));
    name.erase(name.find_last_not_of(' ') + 1);
    name.erase(0, name.find_first_not_of(' '));
    return name;
#elif defined(__ANDROID__)
    char name[PROP_VALUE_MAX] = "";
    if (__system_property_get("ro.soc.model", name) <= 0)
        __system_property_get("ro.board.platform", name);
    return name;
#else
    return "";
#endif
}

std::string system_name()
{
#ifdef _WIN32
    const auto text = [](const wchar_t* value) {
        char out[128] = "";
        DWORD size = sizeof(wchar_t) * 128;
        wchar_t wide[128] = L"";
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", value, RRF_RT_REG_SZ,
                     nullptr, wide, &size);
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, sizeof(out), nullptr, nullptr);
        return std::string(out);
    };
    const std::string build = text(L"CurrentBuildNumber"), version = text(L"DisplayVersion");
    return std::string(std::atoi(build.c_str()) >= 22000 ? "Windows 11 " : "Windows 10 ") + version + " (build " + build + ")";
#elif defined(__ANDROID__)
    const auto property = [](const char* name) {
        char value[PROP_VALUE_MAX] = "";
        __system_property_get(name, value);
        return std::string(value);
    };
    return "Android " + property("ro.build.version.release") + ", " + property("ro.product.manufacturer") + " "
         + property("ro.product.model");
#else
    std::string name = "Linux";
    std::ifstream file("/etc/os-release");
    for (std::string line; std::getline(file, line);)
        if (line.rfind("PRETTY_NAME=", 0) == 0) {
            name = line.substr(12);
            name.erase(std::remove(name.begin(), name.end(), '"'), name.end());
        }
    utsname kernel;
    if (uname(&kernel) == 0)
        name += std::string(" (kernel ") + kernel.release + ")";
    if (const char* desktop = std::getenv("XDG_CURRENT_DESKTOP"))
        name += std::string(", ") + desktop;
    return name;
#endif
}

}  // namespace

namespace crash_log {

std::string file_path(const char* name)
{
    const std::string folder = settings_folder();
    return folder.empty() ? "" : folder + name;
}

void start(bool keep)
{
    static bool started = false;                    // (Android: a process can run main again)
    if (started)
        return;
    started = true;
    g_start = std::chrono::steady_clock::now();
#ifdef __ANDROID__
    if (!keep)
        capture();
#endif
    if (!keep)
        return;
#ifdef _WIN32
    if (const wchar_t* home = _wgetenv(L"USERPROFILE")) {
        char utf8[512] = "";
        WideCharToMultiByte(CP_UTF8, 0, home, -1, utf8, sizeof(utf8), nullptr, nullptr);
        g_home = utf8;
    }
#else
    if (const char* home = std::getenv("HOME"))
        g_home = home;
#endif
    const std::string log = file_path("log.txt"), crash = file_path("crash.txt");
    if (!log.empty()) {
        std::error_code error;
        if (std::filesystem::exists(as_path(crash), error)) {
            std::filesystem::rename(as_path(crash), as_path(file_path("last-crash.txt")), error);
            g_crashed_last_time = !error;
        }
        std::snprintf(g_crash_path, sizeof(g_crash_path), "%s", crash.c_str());
#ifdef _WIN32
        MultiByteToWideChar(CP_UTF8, 0, crash.c_str(), -1, g_crash_path_w, 1024);
#endif
        error.clear();
        const bool old = std::filesystem::exists(as_path(log), error);
        if (old)
            std::filesystem::rename(as_path(log), as_path(file_path("log-previous.txt")), error);
        if (!error) {                               // (else another copy of the game has it open: no log)
#ifdef _WIN32
            g_file = _wfopen(as_path(log).c_str(), L"wbN");
#else
            g_file = std::fopen(log.c_str(), "wbe");
#endif
        }
    }
    const std::time_t now = std::time(nullptr);
    char date[64] = "";
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    log_line("Castle of Illusion " + std::string(app_version()) + ", started " + date);
    set_info(computer_info());
    install_handlers();
    capture();
    std::atexit([] {                                // (before the statics the log uses end)
        drain();
        std::lock_guard<std::mutex> lock(g_mutex);
        g_file = nullptr;
    });
}

void end_process(int code)
{
    drain();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_file)
            std::fflush(g_file);
    }
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT)code);   // (no module's own ending, a driver's among them)
#endif
    std::_Exit(code);
}

void set_info(const std::string& info)
{
    std::snprintf(g_info, sizeof(g_info), "%s", info.c_str());
}

std::string computer_info()
{
    std::string s = "Version: " + std::string(app_version());
#if defined(_M_X64) || defined(__x86_64__)
    s += " (x64)";
#elif defined(__aarch64__)
    s += " (arm64)";
#elif defined(__arm__)
    s += " (arm)";
#endif
    s += "\nSystem: " + system_name();
    const std::string cpu = cpu_name();
    s += "\nProcessor: " + (cpu.empty() ? "" : cpu + ", ") + std::to_string(SDL_GetNumLogicalCPUCores()) + " threads";
    s += "\nMemory: " + std::to_string(SDL_GetSystemRAM()) + " MB\n";
    return s;
}

bool crashed_last_time()
{
    return std::exchange(g_crashed_last_time, false);
}

std::string last_crash()
{
    const std::string path = file_path("last-crash.txt");
    return path.empty() ? "" : read_file(path);
}

namespace {
#ifdef _MSC_VER
#pragma warning(disable : 4717)
#endif
volatile int g_sink;
int overflow(int n)
{
    volatile char block[4096];
    block[n & 4095] = (char)n;
    g_sink = block[0];
    return overflow(n + 1) + block[n & 4095];
}
}  // namespace

void crash_test(const std::string& kind)
{
    std::printf("crash test: %s\n", kind.c_str());
    if (kind == "null") {
        volatile int* volatile p = nullptr;
        *p = 1;
    } else if (kind == "abort") {
        std::abort();
    } else if (kind == "throw") {
        throw std::runtime_error("crash test");
    } else if (kind == "thread") {
        std::thread([] {
            volatile int* volatile p = nullptr;
            *p = 1;
        }).join();
    } else if (kind == "stack") {
        g_sink = overflow(0);
    } else if (kind == "code") {
#ifdef _WIN32
        void* code = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
#else
        void* code = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
#if defined(_M_X64) || defined(__x86_64__)
        const uint8_t ud2[] = {0x50, 0x0F, 0x0B};   // push rax; ud2
#else
        const uint8_t ud2[] = {0, 0, 0, 0};         // udf #0
#endif
        std::memcpy(code, ud2, sizeof(ud2));
#ifndef _WIN32
        mprotect(code, 4096, PROT_READ | PROT_EXEC);
        __builtin___clear_cache((char*)code, (char*)code + 16);
#endif
        reinterpret_cast<void (*)()>(code)();
    }
}

}  // namespace crash_log

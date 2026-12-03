// The log and the crash report, in the settings folder, for bug reports:
//   log.txt             what this run printed (stdout, stderr and SDL's log), log-previous.txt the run before
//   crash.txt           written as the game crashes: the system, where it crashed and the log's end;
//                       kept as last-crash.txt from the next start on
//   system-info.txt     Debug > Copy System Info's text
// The player's home folder is written as ~ in them, so they hold no user name.
#pragma once

#include <string>

namespace crash_log {

// Starts the log and the crash handler. Call once, first thing in main. `keep` false (headless
// runs): no files and no handler (on Android the messages still go to the system's log).
void start(bool keep);

// Text for the top of a crash report (the system information), as known so far.
void set_info(const std::string& info);

// Ends the process at once, with the log complete: nothing is torn down, so a thread still at
// work in a driver can't be pulled from under (the caller has saved what is to be saved).
[[noreturn]] void end_process(int code);

// The computer: version, system, processor and memory. Without OpenGL.
std::string computer_info();

// The last run crashed (its report was found by start): true once.
bool crashed_last_time();

// The kept crash report's text (empty: none).
std::string last_crash();

// The log files' and reports' path, for `name` (empty: no folder).
std::string file_path(const char* name);

// --crash-test KIND (testing): crashes. null, abort, throw, code (outside any module), thread, stack.
void crash_test(const std::string& kind);

}  // namespace crash_log

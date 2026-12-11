# crashy

crashy is an in-process handler for C++ applications. Unlike other libraries like breakpad, it does not simply give you an opaque minidump file to upload to a server. It's designed to allow you to customize almost every part of the processing pipeline and interpret the crash as real C++ structures.

crashy offers the following features:
* Single global in-process handler
* Works on Windows, Linux, macOS, Android and iOS
* Ability to add custom symbolizers, info providers, report sinks, etc.
* Signal & stack overflow safety in handlers, ensuring the handler doesn't die
* Catching of abort() or invalid parameter routines
* Catching of handler crashes - if crashy has a bug or user-provided functions cause an exception, the handler doesn't die and instead tries to safely handle *that* crash.
* Built-in symbolication using DbgHelp (Windows), libunwindstack (Android), atos (macOS), dladdr (all unix)
* Built-in dissassembly of the crash site on x64 and ARM64 (requires `CRASHY_BUILD_DISASM` option)

## Usage

```cpp
#include <crashy/crashy.hpp>

int main() {
    auto h = crashy::CrashHandler::create();
    auto result = h->install();
    if (!result) {
        fmt::println("Failed to install crash handler: {}", result.unwrapErr());
        return 1;
    }

    // The global crash handler is now installed, and will handle any crash that happens
    auto ptr = (volatile int*)0x1234;
    *ptr = 12;
}
```

The `crashy/Extensions.hpp` header offers many points for customizing the crash behavior. For example, you can create a custom sink to choose how the crash report gets displayed to the user:

```cpp
struct MySink : crashy::Sink {
    void process(crashy::CrashReport& report) noexcept {
        // You can access the crash context directly to look at exception data
        auto& ctx = report.context();
        fmt::println("Caught a crash with exception code: {}", ctx.exception.nativeCode);

        // Or use `toString()` to get a string representation in the default format
        fmt::println("Crash report:\n{}", report.toString());
    }
};

int main() {
    auto h = crashy::CrashHandler::create();

    // Adding a custom sink will suppress the default one, so only your sink will be called
    h->addSink(new MySink());

    // ...
}
```

Now, you will see this during the crash:
```
Caught a crash with exception code: 11
Crash report:
2026-12-07 01:18:55.135
The program ran into a fatal error and crashed. Below is a report that identifies the cause of the crash.

=== Exception Information ===
Faulty Module: /tmp/crashy_custom_sink
...
```

For more examples, see [examples](./examples)

## Stack overflows

Unlike all other exceptions, stack overflows require careful handling. On some platforms like Windows they work out of the box (**but this is not guaranteed!**), on others they may simply raise an uncatchable segmentation fault and kill the program.

To properly handle stack overflows, you must call `CrashHandler::enableStackOverflowGuard`. This will allocate memory for an alternate stack and allow safely catching stack overflows **for this, and only this thread**. This means you must call this function at the start of every thread that may overflow its stack, otherwise it may not be caught.

```cpp
#include <crashy/crashy.hpp>

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    // The function returns a result (mmap can fail), but realistically it always succeeds so we just unwrap it
    h->enableStackOverflowGuard().unwrap();

    // From here onwards, any stack overflows happening on main thread should be caught safely
    functionThatRecurses();
}
```

For multi-threaded programs:
```cpp
void myThread() {
    // This is a new thread, so the guard has to be enabled individually here
    crashy::CrashHandler::get()->enableStackOverflowGuard();

    // Now, stack overflows will once again be catchable
    functionThatRecurses();
}

int main() {
    // ...
    std::thread(&myThread).detach();
}
```

> [!NOTE]
> This is not guaranteed to work in Wine due to the way Wine handles stack overflows

## Platform notes

crashy utilizes the following technologies for crash handling:

### Windows
* `SetUnhandledExceptionFilter` for general exceptions, `_set_invalid_parameter_handler`, `_set_purecall_handler`, `signal(SIGABRT, ...)`, `SetConsoleCtrlHandler` for aborts
* `AddVectoredExceptionHandler` and `SetThreadStackGuarantee` for stack overflows
* `RtlVirtualUnwind` for stack unwinding
* `CreateToolhelp32Snapshot` for loaded module list
* DbgHelp for symbolication

### Unix-like platforms (everything besides Windows)
* `sigaction` for all signals
* `mmap` and `sigaltstack` for stack overflows
* `_Unwind_Backtrace` for stack unwinding
* `dladdr` for symbolication

### Linux
* `dl_iterate_phdr` for loaded module list

### Android
* [libunwindstack](https://github.com/geode-sdk/libunwindstack) for stack unwinding, symbolication and loaded module list

### Apple
* `task_info(TASK_DYLD_INFO)` for loaded module list

### macOS
* `atos` for symbolication

## TODO

* lots and lots of testing (general, stack overflows)
* Minimal mode should still write to some sink (file sink?) so report isnt lost? Or allow user sinks but that's riskier
* automated testing?
* stack overflow on android catches but shows up as access violation, might be a hwasan only thing so verify
* full heapless support, `hf` module with heapless st ructs
* `StringBuffer` like thing for more efficient formatting
* sinks that are safe in minimal mode
* path sanitizer extension

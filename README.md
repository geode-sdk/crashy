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

## TODO

* lots and lots of testing (general, stack overflows)
* How should geode handle its raw exception codes used with RaiseException and Mod* ? should we provide a crashy::crash api or expose this info publiclcy
* Minimal mode should still write to some sink (file sink?) so report isnt lost? Or allow user sinks but that's riskier
* last-crashed marker, but maybe should be done geode side
* export macros
* Sigill instruction bytes parsing
* automated testing?
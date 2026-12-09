#include <crashy/crashy.hpp>
#include <chrono>
#include <thread>

int main() {
    auto h = crashy::CrashHandler::create();
    h->install().unwrap();

    std::this_thread::sleep_for(std::chrono::seconds{1});

    fmt::println("hi");

    return 0;
}

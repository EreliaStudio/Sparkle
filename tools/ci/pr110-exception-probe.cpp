#include "threading/worker_pool.hpp"
#include <iostream>
#include <future>
#include <stdexcept>
#include <cstring>

// Standalone task/scheduler probe: no logging or other library dependencies.
namespace spk
{
    Exception::Exception(std::string message, std::source_location location)
        : _message(std::move(message)), _location(location), _formattedMessage(_message) {}
    Exception::Exception(std::string message, std::exception_ptr cause, std::source_location location)
        : _message(std::move(message)), _location(location), _cause(std::move(cause)), _formattedMessage(_message) {}
    const char* Exception::what() const noexcept { return _formattedMessage.c_str(); }
    const std::string& Exception::message() const noexcept { return _message; }
    const std::source_location& Exception::location() const noexcept { return _location; }
    const std::exception_ptr& Exception::cause() const noexcept { return _cause; }
}

int failures = 0;
void check(const char* label, bool result)
{
    std::cout << label << ": " << (result ? "PASS" : "FAIL") << std::endl;
    if (!result) ++failures;
}
void inspect(const char* label, const std::exception_ptr& p, const std::exception_ptr& original)
{
    check(label, p == original);
    try { std::rethrow_exception(p); }
    catch (const std::runtime_error& e) { check("exception payload", std::strcmp(e.what(), "captured failure") == 0); }
    catch (...) { check("exception type", false); }
}
spk::Task<int>::Routine named(spk::Task<void>::Answer gate, std::exception_ptr original)
{
    co_await gate;
    const spk::Task<int>::Routine::Failure value{original};
    check("named Failure construction", value.cause == original);
    co_return value;
}
spk::Task<int>::Routine temporary(spk::Task<void>::Answer gate, std::exception_ptr original)
{
    co_await gate;
    co_return spk::Task<int>::Routine::Failure{original};
}
int main()
{
    std::cout << std::unitbuf;
    const auto original = std::make_exception_ptr(std::runtime_error("captured failure"));
    const auto copy = original;
    check("ordinary copy", copy == original);
    spk::Task<int> direct;
    direct.fail(original);
    inspect("ordinary Task::fail", direct.answer().failure(), original);
    spk::WorkerPool pool(1);
    spk::Task<void> gate;
    auto answer = pool.submit([&]() -> spk::Task<int>::Routine {
        co_await gate.answer();
        check("lambda original still valid", original != nullptr);
        co_return spk::Task<int>::Routine::Failure{original};
    });
    pool.submit([] {}).get();
    gate.validate();
    answer.wait();
    inspect("callable adapter temporary Failure", answer.failure(), original);
    spk::Task<void> second;
    auto namedAnswer = pool.submit(named(second.answer(), original));
    pool.submit([] {}).get();
    second.validate();
    namedAnswer.wait();
    inspect("named Failure", namedAnswer.failure(), original);
    spk::Task<void> third;
    auto directTemporary = pool.submit(temporary(third.answer(), original));
    pool.submit([] {}).get();
    third.validate();
    directTemporary.wait();
    inspect("direct routine temporary Failure", directTemporary.failure(), original);
    spk::Task<void> fourth;
    auto adaptedNamed = pool.submit([&] { return named(fourth.answer(), original); });
    pool.submit([] {}).get();
    fourth.validate();
    adaptedNamed.wait();
    inspect("callable adapter named Failure", adaptedNamed.failure(), original);
    auto wrap = [&] {
        auto wrapper = std::make_exception_ptr(spk::Exception("Chunk generation failed", original));
        try { std::rethrow_exception(wrapper); }
        catch (const spk::Exception& e) { inspect("nested exception cause", e.cause(), original); }
    };
    wrap();
    std::async(std::launch::async, wrap).get();
    return failures == 0 ? 0 : 1;
}

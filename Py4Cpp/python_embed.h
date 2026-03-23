#pragma once

#include <memory>

class PythonProxy
{
public:
    PythonProxy();
    ~PythonProxy();

    PythonProxy(const PythonProxy&) = delete;
    PythonProxy& operator=(const PythonProxy&) = delete;

    bool Initialize(int argc, wchar_t* argv[]) const;
    bool RunFunction(const char* functionName, const char* city) const;
    void Finalize() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#define PY_SSIZE_T_CLEAN
#ifdef _DEBUG
#define PY4CPP_DEBUG_BUILD
#undef _DEBUG
#endif
#include <Python.h>
#ifdef PY4CPP_DEBUG_BUILD
#define _DEBUG
#undef PY4CPP_DEBUG_BUILD
#endif

#include "python_embed.h"

#include <cstdlib>
#include <iostream>
#include <string>

#include <Windows.h>

namespace
{
constexpr const char kModuleName[] = "mylib";

std::wstring PythonHomeFromLoadedDll()
{
    HMODULE h = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&Py_Initialize),
            &h))
        return L"";
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(h, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return L"";
    std::wstring dllPath(buf, buf + n);
    const size_t pos = dllPath.find_last_of(L"\\/");
    if (pos == std::wstring::npos)
        return L"";
    std::wstring dir = dllPath.substr(0, pos);
    const size_t pos2 = dir.find_last_of(L"\\/");
    const std::wstring seg = (pos2 == std::wstring::npos) ? dir : dir.substr(pos2 + 1);
    if (_wcsicmp(seg.c_str(), L"DLLs") == 0 && pos2 != std::wstring::npos)
        return dir.substr(0, pos2);
    return dir;
}

bool PythonLibPresent(const std::wstring& home)
{
    if (home.empty())
        return false;
    const std::wstring probe = home + L"\\Lib\\os.py";
    const DWORD attr = GetFileAttributesW(probe.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring TrimTrailingSeparators(std::wstring p)
{
    while (!p.empty() && (p.back() == L'\\' || p.back() == L'/'))
        p.pop_back();
    return p;
}

std::wstring RegistryInstallPath(HKEY root, const wchar_t* pyVersion)
{
    std::wstring sub = L"Software\\Python\\PythonCore\\";
    sub += pyVersion;
    sub += L"\\InstallPath";
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[MAX_PATH * 2];
    DWORD len = sizeof(buf);
    DWORD type = REG_SZ;
    const LONG qr = RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &len);
    RegCloseKey(hKey);
    if (qr != ERROR_SUCCESS || type != REG_SZ)
        return L"";
    return TrimTrailingSeparators(std::wstring(buf));
}

std::wstring PythonHomeFromRegistryHive(HKEY root)
{
    static const wchar_t* kVersions[] = {L"3.14", L"3.13", L"3.12", L"3.11", L"3.10"};
    for (const wchar_t* v : kVersions)
    {
        const std::wstring p = RegistryInstallPath(root, v);
        if (PythonLibPresent(p))
            return p;
    }
    return L"";
}

std::wstring PythonHomeFromLocalAppDataVersions()
{
    static const wchar_t* kSuffixes[] = {
        L"%LOCALAPPDATA%\\Programs\\Python\\Python314",
        L"%LOCALAPPDATA%\\Programs\\Python\\Python313",
        L"%LOCALAPPDATA%\\Programs\\Python\\Python312",
        L"%LOCALAPPDATA%\\Programs\\Python\\Python311",
        L"%LOCALAPPDATA%\\Programs\\Python\\Python310",
    };
    for (const wchar_t* pat : kSuffixes)
    {
        wchar_t expanded[4096];
        const DWORD n = ExpandEnvironmentStringsW(pat, expanded, 4096);
        if (n == 0 || n > 4096)
            continue;
        const std::wstring p(expanded);
        if (PythonLibPresent(p))
            return p;
    }
    return L"";
}

std::wstring ResolvePythonHome()
{
    wchar_t envBuf[4096];
    size_t envLen = 0;
    if (_wgetenv_s(&envLen, envBuf, L"PYTHONHOME") == 0 && envLen > 1)
    {
        const std::wstring h(TrimTrailingSeparators(envBuf));
        if (PythonLibPresent(h))
            return h;
    }
    if (_wgetenv_s(&envLen, envBuf, L"PYTHON_ROOT") == 0 && envLen > 1)
    {
        const std::wstring h(TrimTrailingSeparators(envBuf));
        if (PythonLibPresent(h))
            return h;
    }
    std::wstring h = PythonHomeFromLoadedDll();
    if (PythonLibPresent(h))
        return h;
    h = PythonHomeFromRegistryHive(HKEY_CURRENT_USER);
    if (!h.empty())
        return h;
    h = PythonHomeFromRegistryHive(HKEY_LOCAL_MACHINE);
    if (!h.empty())
        return h;
    h = PythonHomeFromLocalAppDataVersions();
    if (!h.empty())
        return h;
    return L"";
}

std::wstring GetExeDirectory()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return L".";
    std::wstring p(buf, buf + n);
    size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos)
        return L".";
    return p.substr(0, pos);
}
} // namespace

struct PythonProxy::Impl
{
    PyObject* mod = nullptr;
    bool interpreterReady = false;
    bool finalized = false;
};

PythonProxy::PythonProxy() : impl_(std::make_unique<Impl>()) {}

PythonProxy::~PythonProxy()
{
    Finalize();
}

bool PythonProxy::Initialize(int argc, wchar_t* argv[]) const
{
    (void)argc;
    (void)argv;
    if (impl_->interpreterReady)
        return true;

    PyStatus status;
    PyConfig config;
    PyConfig_InitPythonConfig(&config);

    const std::wstring pythonHome = ResolvePythonHome();

    if (pythonHome.empty() || !PythonLibPresent(pythonHome))
    {
        std::wcerr << L"Py4Cpp: could not find a valid Python installation (Lib\\os.py). "
                   << L"Set PYTHONHOME or PYTHON_ROOT to the full install path, or install Python from python.org.\n";
        PyConfig_Clear(&config);
        return false;
    }

    status = PyConfig_SetString(&config, &config.home, pythonHome.c_str());
    if (PyStatus_Exception(status))
    {
        PyConfig_Clear(&config);
        return false;
    }

    status = Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    if (PyStatus_Exception(status))
        return false;

    impl_->interpreterReady = true;

    std::wstring exeDir = GetExeDirectory();
    PyObject* pathObj = PyUnicode_FromWideChar(exeDir.c_str(), (Py_ssize_t)exeDir.size());
    if (!pathObj)
    {
        std::wcerr << L"PyUnicode_FromWideChar failed\n";
        Finalize();
        return false;
    }

    PyObject* sysPath = PySys_GetObject("path");
    if (!sysPath || PyList_Insert(sysPath, 0, pathObj) != 0)
    {
        std::wcerr << L"Could not extend sys.path\n";
        Py_DECREF(pathObj);
        Finalize();
        return false;
    }
    Py_DECREF(pathObj);

    impl_->mod = PyImport_ImportModule(kModuleName);
    if (!impl_->mod)
    {
        PyErr_Print();
        Finalize();
        return false;
    }

    return true;
}

bool PythonProxy::RunFunction(const char* functionName, const char* city) const 
{
    if (!functionName || !city || !impl_->interpreterReady || !impl_->mod || impl_->finalized)
        return false;

    PyObject* fn = PyObject_GetAttrString(impl_->mod, functionName);
    if (!fn || !PyCallable_Check(fn))
    {
        std::wcerr << L"Python function not callable: ";
        std::wcerr << (functionName ? functionName : "(null)") << L"\n";
        PyErr_Print();
        Py_XDECREF(fn);
        return false;
    }

    PyObject* arg = PyUnicode_FromString(city);
    if (!arg)
    {
        Py_DECREF(fn);
        return false;
    }
    PyObject* args = PyTuple_Pack(1, arg);
    Py_DECREF(arg);

    PyObject* res = PyObject_CallObject(fn, args);
    Py_DECREF(args);
    Py_DECREF(fn);

    if (!res)
    {
        PyErr_Print();
        return false;
    }

    const char* utf8 = PyUnicode_AsUTF8(res);
    if (utf8)
        std::cout << utf8 << "\n";
    Py_DECREF(res);
    return true;
}

void PythonProxy::Finalize() const 
{
    if (impl_->finalized)
        return;

    Py_XDECREF(impl_->mod);
    impl_->mod = nullptr;

    if (impl_->interpreterReady)
    {
        Py_Finalize();
        impl_->interpreterReady = false;
    }

    impl_->finalized = true;
}

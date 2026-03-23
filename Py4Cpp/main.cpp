#include "python_embed.h"

int wmain(int argc, wchar_t* argv[])
{
    PythonProxy py;
    if (!py.Initialize(argc, argv))
        return 1;
    if (!py.RunFunction("greet", "Moscow"))
        return 1;
    py.Finalize();
    return 0;
}

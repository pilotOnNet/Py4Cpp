import os
from pathlib import Path

from setuptools import setup
from setuptools.extension import Extension

from Cython.Build import cythonize

HERE = Path(__file__).resolve().parent
os.chdir(HERE)

pyx_paths = sorted(HERE.glob("**/*.pyx"))
if not pyx_paths:
    raise SystemExit("No .pyx files found under " + str(HERE))

extensions = []
for p in pyx_paths:
    name = p.stem
    extensions.append(Extension(name, [str(p)]))

py_modules = ["helper"] if (HERE / "helper.py").is_file() else []

setup(
    name="py4cpp_cython",
    ext_modules=cythonize(
        extensions,
        compiler_directives={"language_level": "3"},
    ),
    py_modules=py_modules,
)

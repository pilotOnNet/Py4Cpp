# distutils: language = c++
import helper

def greet(_city: str) -> str:
    """_city передаётся из C++, не используется."""
    return helper.current_time()

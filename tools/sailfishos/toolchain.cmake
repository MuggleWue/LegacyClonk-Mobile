# Cross toolchain for Sailfish OS on 64-bit ARM. build_dependencies.sh installs the compiler and sets LC_SAILFISH_TOOLS.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(LC_SAILFISH_CROSS "$ENV{LC_SAILFISH_TOOLS}/root/envs/sfcross/bin/aarch64-conda-linux-gnu")
set(CMAKE_C_COMPILER "${LC_SAILFISH_CROSS}-gcc")
set(CMAKE_CXX_COMPILER "${LC_SAILFISH_CROSS}-g++")
# The C++ library of the system is too old, so it becomes part of the app
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc -Wl,--allow-shlib-undefined -Wl,--as-needed")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

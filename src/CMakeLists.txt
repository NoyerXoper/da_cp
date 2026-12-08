add_library(lib STATIC lib.cpp)

add_executable(main main.cpp)
target_link_libraries(main PRIVATE lib)

find_package(benchmark REQUIRED)
add_executable(bench bench.cpp)
target_link_libraries(bench PRIVATE lib benchmark::benchmark)

add_library(storage STATIC files/mmap.cpp files/storage.cpp)
target_include_directories(storage PUBLIC files)
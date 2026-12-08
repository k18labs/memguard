cmake_minimum_required(VERSION 3.25)
project(memguard_package_consumer LANGUAGES C CXX)

find_package(memguard CONFIG REQUIRED)

add_executable(memguard_package_consumer main.cpp)
target_link_libraries(memguard_package_consumer PRIVATE memguard::core)
target_compile_features(memguard_package_consumer PRIVATE cxx_std_20)

add_executable(memguard_shared_package_consumer shared_main.c)
target_link_libraries(memguard_shared_package_consumer PRIVATE memguard::shared)

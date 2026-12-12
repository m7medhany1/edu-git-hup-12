cmake_minimum_required(VERSION 3.16)
project(eduquality LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Some dev environments (e.g. Codespaces with conda) put an incompatible OpenSSL/yaml-cpp first on the path.
list(APPEND CMAKE_IGNORE_PREFIX_PATH /opt/conda)

find_package(Drogon CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

add_executable(eduquality src/main.cc src/courses.cc src/reviews.cc src/ai.cc src/ai_routes.cc src/quality.cc src/forest.cc src/student.cc src/extra.cc src/final.cc src/more.cc src/hub.cc src/all.cc src/notebooklm.cc)
target_link_libraries(eduquality PRIVATE Drogon::Drogon OpenSSL::Crypto)

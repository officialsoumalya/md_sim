cmake_minimum_required(VERSION 3.10)
project(MarketDataFeedHandler CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -march=native -Wall -Wextra -Wpedantic -Werror=return-type")

# Find Threads (Required for std::thread in the visualizer)
find_package(Threads REQUIRED)


include_directories(src)

# ---------------------------------------------------------
# Exchange Simulator (Server)
# ---------------------------------------------------------
add_executable(exchange_simulator
    src/server/main.cpp
    src/server/exchange_simulator.cpp
)
target_link_libraries(exchange_simulator Threads::Threads)

# ---------------------------------------------------------
# Feed Handler (Client)
# ---------------------------------------------------------
add_executable(feed_client
    src/client/main.cpp
    src/client/socket.cpp
    src/client/parser.cpp
    src/client/feed_handler.cpp
    src/client/visualizer.cpp
    src/common/cache.cpp
    src/common/latency_tracker.cpp
)
target_link_libraries(feed_client Threads::Threads)
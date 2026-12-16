cmake_minimum_required(VERSION 3.16)
project(restaurant_kitchen_system VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_GUI "Build the Qt 6 Desktop GUI (restaurant_gui)" ON)

find_package(Threads REQUIRED)

# Shared core library (common utilities, synchronization wrappers, algorithms)
add_library(b3_core STATIC
    src/common/common_utils.cpp
    src/synchronization/mutex_utils.cpp
    src/synchronization/semaphore_utils.cpp
    src/orders/order_queue.cpp
    src/orders/page_replacement.cpp
    src/kitchen/scheduling.cpp
    src/billing/deadlock_algorithms.cpp
    src/billing/pause_benchmark.cpp
)
target_include_directories(b3_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(b3_core PUBLIC Threads::Threads)
target_compile_options(b3_core PRIVATE -Wall -Wextra -Wpedantic)

# Member 1: Order Terminals
add_executable(terminal_worker src/orders/terminal_worker.cpp)
target_link_libraries(terminal_worker PRIVATE b3_core)
target_compile_options(terminal_worker PRIVATE -Wall -Wextra)

add_executable(order_dispatcher src/orders/order_manager.cpp)
target_link_libraries(order_dispatcher PRIVATE b3_core)
target_compile_options(order_dispatcher PRIVATE -Wall -Wextra)

# Member 2: Kitchen
add_executable(cook_station src/kitchen/cook_station.cpp)
target_link_libraries(cook_station PRIVATE b3_core)
target_compile_options(cook_station PRIVATE -Wall -Wextra)

add_executable(kitchen_manager src/kitchen/kitchen_manager.cpp)
target_link_libraries(kitchen_manager PRIVATE b3_core)
target_compile_options(kitchen_manager PRIVATE -Wall -Wextra)

# Member 3: Billing & Delivery
add_executable(delivery_rider src/billing/delivery_rider.cpp)
target_link_libraries(delivery_rider PRIVATE b3_core)
target_compile_options(delivery_rider PRIVATE -Wall -Wextra)

add_executable(biller src/billing/billing_manager.cpp)
target_link_libraries(biller PRIVATE b3_core)
target_compile_options(biller PRIVATE -Wall -Wextra)

# Qt 6 Desktop GUI
if(BUILD_GUI)
    set(CMAKE_AUTOMOC ON)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)

    add_executable(restaurant_gui
        src/main.cpp
        src/gui/main_window.h
        src/gui/main_window.cpp
        src/gui/dashboard.h
        src/gui/dashboard.cpp
        src/gui/orders_panel.h
        src/gui/orders_panel.cpp
        src/gui/kitchen_panel.h
        src/gui/kitchen_panel.cpp
        src/gui/billing_panel.h
        src/gui/billing_panel.cpp
        src/gui/analytics_panel.h
        src/gui/analytics_panel.cpp
        src/gui/process_monitor.h
        src/gui/process_monitor.cpp
        src/gui/chart_widget.h
        src/gui/chart_widget.cpp
        src/gui/theme.h
    )
    target_link_libraries(restaurant_gui PRIVATE b3_core Qt6::Widgets)
    target_compile_options(restaurant_gui PRIVATE -Wall -Wextra)
endif()

# Automated tests
enable_testing()

add_executable(test_algorithms tests/test_algorithms.cpp)
target_link_libraries(test_algorithms PRIVATE b3_core)
add_test(NAME AlgorithmsTest COMMAND test_algorithms)

add_executable(test_sync_ipc tests/test_sync_ipc.cpp)
target_link_libraries(test_sync_ipc PRIVATE b3_core)
add_test(NAME SyncAndIpcTest COMMAND test_sync_ipc)

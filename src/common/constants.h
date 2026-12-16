#pragma once

#include <array>

namespace b3 {

// Named FIFO paths mandated by the B3 specification
inline constexpr const char* FIFO_ORDERS = "/tmp/b3_orders";
inline constexpr const char* FIFO_READY  = "/tmp/b3_ready";
inline constexpr const char* FIFO_PAID   = "/tmp/b3_paid";
inline constexpr const char* FIFO_CTL    = "/tmp/b3_ctl";

// Synchronization & Buffer Limits
inline constexpr int ORDER_BUFFER_SLOTS     = 10; // Member 1 semaphore capacity
inline constexpr int STOVE_SLOTS            = 2;  // Member 2 semaphore capacity
inline constexpr int RIDER_SLOTS            = 2;  // Member 3 semaphore capacity
inline constexpr int MAX_ORDER_ITEMS        = 8;
inline constexpr int MAX_TABLES             = 12;
inline constexpr int DRAFT_IDLE_TIMEOUT_SEC = 5;  // SIGALRM clears idle drafts every 5s
inline constexpr double TAX_RATE            = 0.10;

// Kitchen cooking station types
enum StationType : int {
    STATION_GRILL = 0,
    STATION_SALAD = 1
};

// Rush-hour global control actions sent via /tmp/b3_ctl
enum ControlAction : int {
    CTL_PAUSE    = 1,
    CTL_RESUME   = 2,
    CTL_SHUTDOWN = 3
};

// Menu item definition used across Order Terminals and Kitchen
struct MenuItem {
    int id;
    const char* name;
    int price_cents;
    int cook_time_ms;
    StationType station;
};

inline constexpr std::array<MenuItem, 10> MENU_CATALOG = {{
    {1, "Classic Beef Burger",   950,  2200, STATION_GRILL},
    {2, "BBQ Chicken Steak",     1300, 3200, STATION_GRILL},
    {3, "Grilled Lamb Chops",    1650, 3800, STATION_GRILL},
    {4, "Crispy Chicken Wings",  850,  1800, STATION_GRILL},
    {5, "Garlic Herb Fries",     450,  1200, STATION_GRILL},
    {6, "Caesar Salad",          750,  1100, STATION_SALAD},
    {7, "Greek Feta Bowl",       800,  1300, STATION_SALAD},
    {8, "Avocado Quinoa Salad",  900,  1500, STATION_SALAD},
    {9, "Fresh Garden Coleslaw", 400,  800,  STATION_SALAD},
    {10, "Spicy Grilled Wrap",   1000, 2000, STATION_GRILL}
}};

inline const MenuItem* findMenuItem(int item_id) {
    for (const auto& item : MENU_CATALOG) {
        if (item.id == item_id) {
            return &item;
        }
    }
    return nullptr;
}

} // namespace b3

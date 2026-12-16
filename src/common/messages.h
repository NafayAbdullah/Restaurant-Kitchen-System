#pragma once

#include "common/constants.h"
#include <cstdint>

namespace b3 {

// Fixed-size structs sent over POSIX pipes and FIFOs.
// Keeping each struct <= 4096 bytes (Linux PIPE_BUF) guarantees atomic FIFO writes.

struct OrderItem {
    int32_t item_id;
    int32_t qty;
    int32_t unit_price_cents;
};

// Terminal Worker -> Order Dispatcher (pipe) AND Order Dispatcher -> Kitchen (/tmp/b3_orders)
struct OrderMessage {
    int32_t order_id;
    int32_t table_no;
    int32_t terminal_id;     // 1 or 2
    int32_t is_takeaway;     // 0 = dine-in, 1 = take-away delivery
    int32_t item_count;      // 1 .. MAX_ORDER_ITEMS
    OrderItem items[MAX_ORDER_ITEMS];
    char address[64];
    int64_t created_ms;
};
static_assert(sizeof(OrderMessage) <= 4096, "OrderMessage must fit in PIPE_BUF");

// Kitchen Manager -> Cook Station (pipe)
struct DishTicket {
    int32_t order_id;
    int32_t dish_seq;
    int32_t station_type;    // STATION_GRILL or STATION_SALAD
    int32_t cook_time_ms;
    int32_t item_id;
    char item_name[32];
};
static_assert(sizeof(DishTicket) <= 4096, "DishTicket must fit in PIPE_BUF");

// Cook Station -> Kitchen Manager (pipe)
struct DishCompletion {
    int32_t order_id;
    int32_t dish_seq;
    int32_t station_type;
    int32_t cook_time_ms;
    int32_t worker_pid;
    int32_t status;          // 0 = started, 1 = completed
    char item_name[32];
};
static_assert(sizeof(DishCompletion) <= 4096, "DishCompletion must fit in PIPE_BUF");

// Kitchen Manager -> Billing (/tmp/b3_ready)
struct ReadyOrderMessage {
    int32_t order_id;
    int32_t table_no;
    int32_t is_takeaway;
    int32_t dishes_ready;
    int32_t total_prep_ms;
    int32_t subtotal_cents;
    char address[64];
};
static_assert(sizeof(ReadyOrderMessage) <= 4096, "ReadyOrderMessage must fit in PIPE_BUF");

// Billing -> Order Terminals (/tmp/b3_paid)
struct PaidMessage {
    int32_t order_id;
    int32_t table_no;
    int32_t total_paid_cents;
    int32_t is_takeaway;
    int32_t delivered;       // 1 if delivery completed or dine-in paid
};
static_assert(sizeof(PaidMessage) <= 4096, "PaidMessage must fit in PIPE_BUF");

// Biller -> Delivery Rider (pipe)
struct DeliveryTask {
    int32_t order_id;
    int32_t table_no;
    int32_t total_paid_cents;
    char address[64];
};
static_assert(sizeof(DeliveryTask) <= 4096, "DeliveryTask must fit in PIPE_BUF");

// GUI -> Kitchen Manager (/tmp/b3_ctl)
struct ControlCommand {
    int32_t action;          // ControlAction
    int32_t orders_pgid;
    int32_t kitchen_pgid;
    int32_t delivery_pgid;
};
static_assert(sizeof(ControlCommand) <= 4096, "ControlCommand must fit in PIPE_BUF");

} // namespace b3

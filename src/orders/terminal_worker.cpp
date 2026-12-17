#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <signal.h>
#include <sstream>
#include <string>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_running = 1;

void onShutdownSignal(int) {
    g_running = 0;
}

bool parseOrderLine(const std::string& line, int terminal_id, b3::OrderMessage& out) {
    // Expected format: ORDER|<order_id>|<table>|<takeaway>|<id1:qty1,id2:qty2>|<address>
    std::stringstream ss(line);
    std::string tag, s_order_id, s_table, s_takeaway, s_items, s_addr;

    if (!std::getline(ss, tag, '|') || tag != "ORDER") return false;
    if (!std::getline(ss, s_order_id, '|')) return false;
    if (!std::getline(ss, s_table, '|')) return false;
    if (!std::getline(ss, s_takeaway, '|')) return false;
    if (!std::getline(ss, s_items, '|')) return false;
    std::getline(ss, s_addr); // optional

    std::memset(&out, 0, sizeof(out));
    out.order_id = std::atoi(s_order_id.c_str());
    out.table_no = std::atoi(s_table.c_str());
    out.terminal_id = terminal_id;
    out.is_takeaway = std::atoi(s_takeaway.c_str()) ? 1 : 0;
    out.created_ms = b3::nowMs();

    if (s_addr.empty()) {
        std::snprintf(out.address, sizeof(out.address), "Table %d", out.table_no);
    } else {
        std::snprintf(out.address, sizeof(out.address), "%s", s_addr.c_str());
    }

    std::stringstream items_ss(s_items);
    std::string pair;
    while (std::getline(items_ss, pair, ',') && out.item_count < b3::MAX_ORDER_ITEMS) {
        auto colon = pair.find(':');
        if (colon == std::string::npos) continue;
        int item_id = std::atoi(pair.substr(0, colon).c_str());
        int qty = std::atoi(pair.substr(colon + 1).c_str());
        const b3::MenuItem* item = b3::findMenuItem(item_id);
        if (!item || qty <= 0) continue;

        out.items[out.item_count].item_id = item_id;
        out.items[out.item_count].qty = qty;
        out.items[out.item_count].unit_price_cents = item->price_cents;
        ++out.item_count;
    }

    return b3::isValidOrder(out);
}

} // namespace

int main(int argc, char* argv[]) {
    int terminal_id = 1;
    pid_t requested_pgid = 0;

    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--id") == 0) {
            terminal_id = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--pgid") == 0) {
            requested_pgid = static_cast<pid_t>(std::atoi(argv[i + 1]));
        }
    }

    // Join the Orders worker process group so killpg(SIGSTOP/SIGCONT) controls all workers together.
    setpgid(0, requested_pgid);

    b3::ignoreSigpipe();
    b3::installSignalHandler(SIGTERM, onShutdownSignal);
    b3::installSignalHandler(SIGINT, onShutdownSignal);

    std::string line;
    while (g_running && std::getline(std::cin, line)) {
        if (line == "QUIT") {
            break;
        }
        b3::OrderMessage msg{};
        if (!parseOrderLine(line, terminal_id, msg)) {
            std::cerr << "[terminal_worker " << terminal_id << "] Invalid order line ignored: "
                      << line << "\n";
            continue;
        }

        // Write validated OrderMessage over unnamed pipe (STDOUT_FILENO) to order_dispatcher.
        if (b3::writeExact(STDOUT_FILENO, &msg, sizeof(msg)) < 0) {
            break;
        }
    }

    return 0;
}

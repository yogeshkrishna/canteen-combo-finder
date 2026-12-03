#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "canteen.h"
#include "orders.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET Socket;
#define close_socket closesocket
#define header_compare _strnicmp
#else
#include <arpa/inet.h>
#include <signal.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Socket;
#define INVALID_SOCKET (-1)
#define close_socket close
#define header_compare strncasecmp
#endif

typedef struct {
    const char *url;
    const char *file;
    const char *type;
} Asset;

static const Asset assets[] = {
    {"/",                     "web/index.html",       "text/html; charset=utf-8"},
    {"/styles.css",           "web/styles.css",       "text/css; charset=utf-8"},
    {"/app.js",               "web/app.js",           "text/javascript; charset=utf-8"},
    {"/orders.js",            "web/orders.js",        "text/javascript; charset=utf-8"},
    {"/orders.css",           "web/orders.css",       "text/css; charset=utf-8"},
    {"/assets/stall.webp",    "web/assets/stall.webp", "image/webp"},
    {"/assets/bricolage.woff2", "web/assets/bricolage.woff2", "font/woff2"},
};

static bool send_bytes(Socket socket, const char *bytes, int length) {
    while (length > 0) {
        int sent = (int)send(socket, bytes, length, 0);
        if (sent <= 0) {
            return false;
        }
        bytes += sent;
        length -= sent;
    }
    return true;
}

static bool send_header(Socket socket, const char *status, const char *type, size_t length) {
    char header[256];
    int written = snprintf(header, sizeof header,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, type, length);
    return written > 0 && (size_t)written < sizeof header && send_bytes(socket, header, written);
}

static void send_json(Socket socket, const char *status, const char *json) {
    size_t length = strlen(json);
    if (send_header(socket, status, "application/json; charset=utf-8", length)) {
        send_bytes(socket, json, (int)length);
    }
}

static void send_asset(Socket socket, const Asset *asset) {
    FILE *file = fopen(asset->file, "rb");
    if (file == NULL) {
        send_json(socket, "404 Not Found", "{\"error\":\"File not found.\"}");
        return;
    }

    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0) {
        length = ftell(file);
    }
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot read file.\"}");
        fclose(file);
        return;
    }

    if (send_header(socket, "200 OK", asset->type, (size_t)length)) {
        char buffer[4096];
        size_t received;
        while ((received = fread(buffer, 1, sizeof buffer, file)) > 0) {
            if (!send_bytes(socket, buffer, (int)received)) {
                break;
            }
        }
    }
    fclose(file);
}

static void send_menu(Socket socket) {
    char json[4096];
    size_t length = (size_t)snprintf(json, sizeof json, "{\"maxBudget\":%d,\"items\":[", MAX_BUDGET);
    for (int id = 0; id < MENU_SIZE; ++id) {
        const MenuItem *item = &menu[id];
        int written = snprintf(json + length, sizeof json - length,
            "%s{\"id\":%d,\"name\":\"%s\",\"category\":\"%s\",\"icon\":\"%s\",\"price\":%d}",
            id == 0 ? "" : ",", id, item->name, item->category, item->icon, item->price);
        if (written < 0 || (size_t)written >= sizeof json - length - 2) {
            send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot load menu.\"}");
            return;
        }
        length += (size_t)written;
    }
    memcpy(json + length, "]}", 3);
    send_json(socket, "200 OK", json);
}

static bool read_int(const char *text, int minimum, int maximum, int *value, const char **after) {
    if (*text < '0' || *text > '9') {
        return false;
    }
    errno = 0;
    char *end;
    long number = strtol(text, &end, 10);
    if (errno == ERANGE || number < minimum || number > maximum) {
        return false;
    }
    *value = (int)number;
    *after = end;
    return true;
}

static bool read_item_mask(const char *text, uint32_t *items, const char **after) {
    for (;;) {
        int id;
        const char *end;
        if (!read_int(text, 0, MENU_SIZE - 1, &id, &end)) {
            return false;
        }
        uint32_t bit = item_bit(id);
        if ((*items & bit) != 0) {
            return false;
        }
        *items |= bit;

        if (*end == ',') {
            text = end + 1;
        } else if (strncmp(end, "%2C", 3) == 0 || strncmp(end, "%2c", 3) == 0) {
            text = end + 3;
        } else {
            *after = end;
            return true;
        }
    }
}

typedef struct {
    int budget;
    int count;
    int cursor;
    int offset;
    uint32_t locked;
} ComboQuery;

static bool read_combo_query(const char *query, ComboQuery *options, bool browsing) {
    *options = (ComboQuery){.budget = -1, .count = -1, .offset = -1};
    while (query != NULL) {
        const char *end;
        if (strncmp(query, "budget=", 7) == 0 && options->budget == -1) {
            if (!read_int(query + 7, 0, MAX_BUDGET, &options->budget, &end)) {
                return false;
            }
        } else if (strncmp(query, "count=", 6) == 0 && options->count == -1) {
            if (!read_int(query + 6, 1, MENU_SIZE, &options->count, &end)) {
                return false;
            }
        } else if (strncmp(query, "locked=", 7) == 0 && options->locked == 0) {
            if (!read_item_mask(query + 7, &options->locked, &end)) {
                return false;
            }
        } else if (!browsing && strncmp(query, "cursor=", 7) == 0 && options->cursor == 0) {
            if (!read_int(query + 7, 1, MENU_MASK, &options->cursor, &end)) {
                return false;
            }
        } else if (browsing && strncmp(query, "offset=", 7) == 0 && options->offset == -1) {
            if (!read_int(query + 7, 0, MENU_MASK, &options->offset, &end)) {
                return false;
            }
        } else {
            return false;
        }

        if (*end == '\0') {
            break;
        }
        if (*end != '&') {
            return false;
        }
        query = end + 1;
    }
    return options->budget >= 0 && options->count >= 1;
}

static void send_knapsack(Socket socket, const KnapsackTable *table, const Combo *combo) {
    // A uint32_t takes at most ten decimal digits. Leave room for separators and metadata.
    size_t capacity = 128 + (size_t)table->rows * (table->columns * 11u + 3u);
    char *json = malloc(capacity);
    if (json == NULL) {
        send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot prepare the knapsack table.\"}");
        return;
    }

    char best[16] = "null";
    if (combo->status == COMBO_FOUND) {
        snprintf(best, sizeof best, "%d", combo->total - table->locked_total);
    }
    size_t length = (size_t)snprintf(json, capacity,
        "{\"lockedTotal\":%d,\"step\":%d,\"best\":%s,\"minimum\":%d,\"ways\":[",
        table->locked_total, table->step, best, combo->minimum);
    for (int row = 0; row < table->rows; ++row) {
        if (row > 0) {
            json[length++] = ',';
        }
        json[length++] = '[';
        for (int column = 0; column < table->columns; ++column) {
            uint32_t ways = table->ways[(size_t)row * table->columns + column];
            length += (size_t)snprintf(json + length, capacity - length,
                "%s%u", column == 0 ? "" : ",", (unsigned)ways);
        }
        json[length++] = ']';
    }
    memcpy(json + length, "]}", 3);
    send_json(socket, "200 OK", json);
    free(json);
}

static size_t append_item_list(char *json, size_t capacity, uint32_t items) {
    size_t length = 0;
    json[length++] = '[';
    const char *separator = "";
    for (int id = 0; id < MENU_SIZE; ++id) {
        if (items & item_bit(id)) {
            length += (size_t)snprintf(json + length, capacity - length, "%s%d", separator, id);
            separator = ",";
        }
    }
    memcpy(json + length, "]", 2);
    return length + 1;
}

static void send_combo(Socket socket, const char *query, bool include_table) {
    ComboQuery options;
    if (!read_combo_query(query, &options, false)) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid budget, item count, or locked item IDs.\"}");
        return;
    }

    KnapsackTable table;
    Combo combo = find_combo(options.budget, options.count, options.locked, (uint32_t)options.cursor,
                             include_table ? &table : NULL);
    if (combo.status == COMBO_OUT_OF_MEMORY) {
        send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot calculate the combo.\"}");
        return;
    }
    if (include_table && table.ways != NULL) {
        send_knapsack(socket, &table, &combo);
        free(table.ways);
        return;
    }

    char json[256];
    if (combo.status == COMBO_FOUND) {
        size_t length = (size_t)snprintf(json, sizeof json,
            "{\"found\":true,\"total\":%d,\"left\":%d,\"more\":%s,\"matches\":%u,\"cursor\":%u,\"ids\":",
            combo.total, options.budget - combo.total, combo.more ? "true" : "false",
            (unsigned)combo.matches, (unsigned)combo.items);
        length += append_item_list(json + length, sizeof json - length, combo.items);
        memcpy(json + length, "}", 2);
    } else if (combo.status == COMBO_LOCK_COUNT) {
        snprintf(json, sizeof json, "{\"found\":false,\"reason\":\"locked-count\",\"lockedCount\":%d}",
            combo.locked_count);
    } else if (combo.status == COMBO_LOCK_BUDGET) {
        snprintf(json, sizeof json, "{\"found\":false,\"reason\":\"locked-budget\",\"minimum\":%d}",
            combo.minimum);
    } else {
        snprintf(json, sizeof json, "{\"found\":false,\"minimum\":%d}", combo.minimum);
    }
    send_json(socket, "200 OK", json);
}

static void send_combo_page(Socket socket, const char *query) {
    ComboQuery options;
    if (!read_combo_query(query, &options, true)) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid combo list request.\"}");
        return;
    }

    ComboPage page = {.offset = options.offset < 0 ? 0 : (uint32_t)options.offset};
    Combo combo = find_combo_page(options.budget, options.count, options.locked, &page);
    if (combo.status == COMBO_OUT_OF_MEMORY) {
        send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot calculate the combos.\"}");
        return;
    }

    // Each choice contains its price, mask and at most twenty two-digit dish IDs.
    char json[64 + COMBO_PAGE_SIZE * 128];
    size_t length = (size_t)snprintf(json, sizeof json,
        "{\"matches\":%u,\"choices\":[", (unsigned)combo.matches);
    for (int index = 0; index < page.count; ++index) {
        const ComboChoice *choice = &page.choices[index];
        length += (size_t)snprintf(json + length, sizeof json - length,
            "%s{\"total\":%d,\"cursor\":%u,\"ids\":", index == 0 ? "" : ",",
            choice->total, (unsigned)choice->items);
        length += append_item_list(json + length, sizeof json - length, choice->items);
        json[length++] = '}';
    }
    memcpy(json + length, "]}", 3);
    send_json(socket, "200 OK", json);
}

typedef struct {
    const char *customer;
    const char *request;
    uint32_t items;
    int token;
    int version;
} OrderQuery;

static bool is_order_key(const char *text) {
    return strlen(text) == ORDER_KEY_SIZE && strspn(text, "0123456789abcdef") == ORDER_KEY_SIZE;
}

static bool read_order_query(char *query, OrderQuery *options) {
    *options = (OrderQuery){0};
    while (query != NULL) {
        char *next = strchr(query, '&');
        if (next != NULL) {
            *next++ = '\0';
        }
        char *value = strchr(query, '=');
        if (value == NULL) {
            return false;
        }
        *value++ = '\0';

        const char *end;
        if (strcmp(query, "customer") == 0 && options->customer == NULL && is_order_key(value)) {
            options->customer = value;
        } else if (strcmp(query, "request") == 0 && options->request == NULL && is_order_key(value)) {
            options->request = value;
        } else if (strcmp(query, "items") == 0 && options->items == 0) {
            if (!read_item_mask(value, &options->items, &end) || *end != '\0') {
                return false;
            }
        } else if (strcmp(query, "token") == 0 && options->token == 0) {
            if (!read_int(value, 1, INT_MAX, &options->token, &end) || *end != '\0') {
                return false;
            }
        } else if (strcmp(query, "version") == 0 && options->version == 0) {
            if (!read_int(value, 1, INT_MAX, &options->version, &end) || *end != '\0') {
                return false;
            }
        } else {
            return false;
        }
        query = next;
    }
    return true;
}

static bool has_order_header(const char *line) {
    const char name[] = "X-Canteen-Order:";
    const char *end;
    while ((end = strstr(line, "\r\n")) != NULL && end != line) {
        if ((size_t)(end - line) > sizeof name - 1 && header_compare(line, name, sizeof name - 1) == 0) {
            const char *value = line + sizeof name - 1;
            while (value < end && (*value == ' ' || *value == '\t')) {
                ++value;
            }
            while (end > value && (end[-1] == ' ' || end[-1] == '\t')) {
                --end;
            }
            return end - value == 1 && *value == '1';
        }
        line = end + 2;
    }
    return false;
}

static size_t append_ticket_json(char *json, size_t capacity, const Order *order, size_t position) {
    size_t length = (size_t)snprintf(json, capacity,
        "{\"token\":%d,\"version\":%d,\"total\":%d,\"position\":%zu,\"items\":",
        order->token, order->version, order->total, position);
    length += append_item_list(json + length, capacity - length, order->items);
    memcpy(json + length, "}", 2);
    return length + 1;
}

static void send_order_error(Socket socket, OrderResult result) {
    if (result == ORDER_MISSING) {
        send_json(socket, "404 Not Found", "{\"error\":\"That order could not be found.\"}");
    } else if (result == ORDER_CONFLICT) {
        send_json(socket, "409 Conflict", "{\"error\":\"That order changed. Check the latest tickets and try again.\"}");
    } else {
        send_json(socket, "503 Service Unavailable", "{\"error\":\"The order database is unavailable. Try again in a moment.\"}");
    }
}

static void send_order_board(Socket socket, const OrderBoard *board, const char *customer,
                             bool acknowledge) {
    static const char *names[] = {"queued", "ready", "collected"};
    size_t capacity = 80;
    for (int lane = 0; lane < ORDER_STAGE_COUNT; ++lane) {
        // Each ticket has four numbers and at most twenty two-digit dish IDs.
        capacity += board->queues[lane].count * 256;
    }
    char *json = malloc(capacity);
    if (json == NULL) {
        send_order_error(socket, ORDER_STORAGE_ERROR);
        return;
    }
    size_t length = (size_t)snprintf(json, capacity, "%s", acknowledge ? "{\"ok\":true,\"board\":{" : "{");
    for (int lane = 0; lane < ORDER_STAGE_COUNT; ++lane) {
        length += (size_t)snprintf(json + length, capacity - length, "%s\"%s\":[",
            lane == 0 ? "" : ",", names[lane]);
        size_t position = 0;
        bool first = true;
        for (const Order *order = board->queues[lane].head; order != NULL; order = order->next) {
            ++position;
            if (customer != NULL && strcmp(order->customer, customer) != 0) {
                continue;
            }
            if (!first) {
                json[length++] = ',';
            }
            length += append_ticket_json(json + length, capacity - length, order, position);
            first = false;
        }
        json[length++] = ']';
    }
    memcpy(json + length, acknowledge ? "}}" : "}", acknowledge ? 3 : 2);
    send_json(socket, "200 OK", json);
    free(json);
}

static void handle_orders(Socket socket, OrderStore *store, const char *method,
                          const char *path, char *query, const char *headers) {
    bool collection = strcmp(path, "/api/orders") == 0;
    bool reading = strcmp(method, "GET") == 0 && collection;
    if (!reading && strcmp(method, "POST") != 0) {
        send_json(socket, "405 Method Not Allowed", "{\"error\":\"Use POST to update orders.\"}");
        return;
    }
    // A cross-origin form cannot supply this header, and the server allows no CORS preflights.
    if (!reading && !has_order_header(headers)) {
        send_json(socket, "403 Forbidden", "{\"error\":\"Open the canteen to update orders.\"}");
        return;
    }

    OrderQuery options;
    if (read_order_query(query, &options)) {
        if (reading && options.request == NULL && options.items == 0 && options.token == 0 && options.version == 0) {
            OrderBoard board;
            if (orders_read(store, options.customer, &board)) {
                send_order_board(socket, &board, options.customer, false);
                orders_free_board(&board);
            } else {
                send_order_error(socket, ORDER_STORAGE_ERROR);
            }
            return;
        }
        if (!reading && collection && options.customer != NULL && options.request != NULL &&
                options.items != 0 && options.token == 0 && options.version == 0) {
            int token;
            OrderResult result = orders_place(store, options.customer, options.request, options.items, &token);
            if (result != ORDER_OK) {
                send_order_error(socket, result);
            } else {
                char json[64];
                snprintf(json, sizeof json, "{\"token\":%d}", token);
                send_json(socket, "200 OK", json);
            }
            return;
        }
        if (!collection && options.items == 0 && options.request == NULL && options.token > 0 && options.version > 0) {
            static const struct {
                const char *path;
                OrderAction action;
            } operations[] = {
                {"/api/orders/cook-next", ORDER_COOK_NEXT},
                {"/api/orders/cook", ORDER_COOK},
                {"/api/orders/first", ORDER_MOVE_FIRST},
                {"/api/orders/return", ORDER_RETURN},
                {"/api/orders/collect", ORDER_COLLECT}
            };
            for (size_t index = 0; index < sizeof operations / sizeof operations[0]; ++index) {
                OrderAction action = operations[index].action;
                if (strcmp(path, operations[index].path) == 0 &&
                        (action == ORDER_COLLECT) == (options.customer != NULL)) {
                    OrderBoard board;
                    OrderBoard *updated = action == ORDER_COLLECT ? NULL : &board;
                    OrderResult result = orders_change(store, action, options.token, options.version,
                                                       options.customer, updated);
                    if (result != ORDER_OK) {
                        send_order_error(socket, result);
                    } else if (updated != NULL) {
                        send_order_board(socket, updated, NULL, true);
                        orders_free_board(updated);
                    } else {
                        send_json(socket, "200 OK", "{\"ok\":true}");
                    }
                    return;
                }
            }
        }
    }
    send_json(socket, "400 Bad Request", "{\"error\":\"Check the order details and try again.\"}");
}

static void handle_request(Socket socket, OrderStore *orders) {
    char request[16384] = "";
    size_t length = 0;
    while (strstr(request, "\r\n\r\n") == NULL && length + 1 < sizeof request) {
        int received = (int)recv(socket, request + length, (int)(sizeof request - length - 1), 0);
        if (received <= 0) {
            return;
        }
        length += (size_t)received;
        request[length] = '\0';
    }

    char *line_end = strstr(request, "\r\n");
    if (line_end == NULL || strstr(request, "\r\n\r\n") == NULL) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid HTTP request.\"}");
        return;
    }
    const char *headers = line_end + 2;
    *line_end = '\0';

    char method[16], path[1024], version[16], extra;
    if (sscanf(request, "%15s %1023s %15s %c", method, path, version, &extra) != 3 ||
            (strcmp(version, "HTTP/1.1") != 0 && strcmp(version, "HTTP/1.0") != 0)) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid HTTP request.\"}");
        return;
    }
    char *query = strchr(path, '?');
    if (query != NULL) {
        *query++ = '\0';
    }
    if (strcmp(path, "/api/orders") == 0 || strncmp(path, "/api/orders/", 12) == 0) {
        handle_orders(socket, orders, method, path, query, headers);
        return;
    }
    if (strcmp(method, "GET") != 0) {
        send_json(socket, "405 Method Not Allowed", "{\"error\":\"This server accepts GET requests.\"}");
        return;
    }

    if (strcmp(path, "/api/menu") == 0) {
        send_menu(socket);
        return;
    }
    if (strcmp(path, "/api/combo") == 0) {
        send_combo(socket, query, false);
        return;
    }
    if (strcmp(path, "/api/combos") == 0) {
        send_combo_page(socket, query);
        return;
    }
    if (strcmp(path, "/api/knapsack") == 0) {
        send_combo(socket, query, true);
        return;
    }
    for (size_t index = 0; index < sizeof assets / sizeof assets[0]; ++index) {
        if (strcmp(path, assets[index].url) == 0) {
            send_asset(socket, &assets[index]);
            return;
        }
    }
    send_json(socket, "404 Not Found", "{\"error\":\"Page not found.\"}");
}

static void set_client_timeouts(Socket socket) {
#ifdef _WIN32
    DWORD timeout = 1500;
#else
    struct timeval timeout = {.tv_sec = 1, .tv_usec = 500000};
#endif
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof timeout);
}

static int serve(int port, bool bind_all, OrderStore *orders) {
    Socket server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        fputs("Could not create the canteen server socket.\n", stderr);
        return 1;
    }
#ifndef _WIN32
    const int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif

    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);
    address.sin_addr.s_addr = htonl(bind_all ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(server, (const struct sockaddr *)&address, sizeof address) != 0 || listen(server, 16) != 0) {
        fprintf(stderr, "Could not listen on port %d. Try another port.\n", port);
        close_socket(server);
        return 1;
    }

    printf("Canteen Combo Finder is open at http://%s:%d/\n", bind_all ? "0.0.0.0" : "127.0.0.1", port);
    fflush(stdout);
    for (;;) {
        Socket client = accept(server, NULL, NULL);
        if (client == INVALID_SOCKET) {
            break;
        }
        set_client_timeouts(client);
        handle_request(client, orders);
        close_socket(client);
    }

    close_socket(server);
    return 1;
}

#ifndef _WIN32
static void stop_server(int signum) {
    (void)signum;
    _Exit(EXIT_SUCCESS);
}
#endif

int main(int argc, char **argv) {
    int port = 8765;
    const char *port_setting = argc == 2 ? argv[1] : getenv("PORT");
    const char *end;
    if (argc > 2 || (port_setting != NULL && (!read_int(port_setting, 1, 65535, &port, &end) || *end != '\0'))) {
        fputs("Use a port number from 1 to 65535 in PORT or as a command-line argument.\n", stderr);
        return 1;
    }
    const char *bind_setting = getenv("CANTEEN_BIND_ALL");
    bool bind_all = bind_setting != NULL && strcmp(bind_setting, "1") == 0;
    const char *database = getenv("CANTEEN_ORDERS_DB");
    OrderStore *orders = orders_open(database != NULL ? database : "canteen-orders.sqlite3");
    if (orders == NULL) {
        return 1;
    }

#ifdef _WIN32
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) {
        fputs("Could not start Winsock.\n", stderr);
        orders_close(orders);
        return 1;
    }
#else
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, stop_server);
#endif
    int status = serve(port, bind_all, orders);
    orders_close(orders);
#ifdef _WIN32
    WSACleanup();
#endif
    return status;
}

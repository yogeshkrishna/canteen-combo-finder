#include "orders.h"
#include "canteen.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// MinGW can link Windows' built-in SQLite DLL, which exposes the SQLite C API.
typedef OrderStore sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef int64_t sqlite3_int64;

enum { SQLITE_OK = 0, SQLITE_ROW = 100, SQLITE_DONE = 101 };

int sqlite3_open(const char *, sqlite3 **);
int sqlite3_close(sqlite3 *);
const char *sqlite3_errmsg(sqlite3 *);
int sqlite3_busy_timeout(sqlite3 *, int);
int sqlite3_exec(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **);
int sqlite3_prepare_v2(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
int sqlite3_bind_int(sqlite3_stmt *, int, int);
int sqlite3_bind_int64(sqlite3_stmt *, int, sqlite3_int64);
int sqlite3_bind_text(sqlite3_stmt *, int, const char *, int, void (*)(void *));
int sqlite3_step(sqlite3_stmt *);
int sqlite3_finalize(sqlite3_stmt *);
int sqlite3_column_int(sqlite3_stmt *, int);
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt *, int);
const unsigned char *sqlite3_column_text(sqlite3_stmt *, int);
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3 *);
#else
#include <sqlite3.h>
#endif

#define ORDER_COLUMNS "token,version,stage,items,total,position,customer"

static void append(OrderQueue *queue, Order *order) {
    order->previous = queue->tail;
    order->next = NULL;
    if (queue->tail != NULL) {
        queue->tail->next = order;
    } else {
        queue->head = order;
    }
    queue->tail = order;
    ++queue->count;
}

static void prepend(OrderQueue *queue, Order *order) {
    order->next = queue->head;
    order->previous = NULL;
    if (queue->head != NULL) {
        queue->head->previous = order;
    } else {
        queue->tail = order;
    }
    queue->head = order;
    ++queue->count;
}

static void unlink_order(OrderQueue *queue, Order *order) {
    if (order->previous != NULL) {
        order->previous->next = order->next;
    } else {
        queue->head = order->next;
    }
    if (order->next != NULL) {
        order->next->previous = order->previous;
    } else {
        queue->tail = order->previous;
    }
    order->previous = NULL;
    order->next = NULL;
    --queue->count;
}

static Order *find_order(const OrderQueue *queue, int token) {
    for (Order *order = queue->head; order != NULL; order = order->next) {
        if (order->token == token) {
            return order;
        }
    }
    return NULL;
}

void orders_free_board(OrderBoard *board) {
    for (int lane = 0; lane < ORDER_STAGE_COUNT; ++lane) {
        Order *order = board->queues[lane].head;
        while (order != NULL) {
            Order *next = order->next;
            free(order);
            order = next;
        }
        board->queues[lane] = (OrderQueue){0};
    }
}

static bool execute(OrderStore *store, const char *sql) {
    return sqlite3_exec(store, sql, NULL, NULL, NULL) == SQLITE_OK;
}

OrderStore *orders_open(const char *path) {
    OrderStore *store = NULL;
    if (sqlite3_open(path, &store) == SQLITE_OK &&
            sqlite3_busy_timeout(store, 1500) == SQLITE_OK &&
            execute(store,
                "CREATE TABLE IF NOT EXISTS orders ("
                "token INTEGER PRIMARY KEY AUTOINCREMENT CHECK(token BETWEEN 1 AND 2147483647),"
                "version INTEGER NOT NULL DEFAULT 1 CHECK(version BETWEEN 1 AND 2147483647),"
                "customer TEXT NOT NULL CHECK(length(customer) = 32),"
                "request TEXT NOT NULL CHECK(length(request) = 32),"
                "items INTEGER NOT NULL CHECK(items > 0),"
                "total INTEGER NOT NULL CHECK(total >= 0),"
                "stage INTEGER NOT NULL CHECK(stage BETWEEN 0 AND 2),"
                "position INTEGER NOT NULL,"
                "UNIQUE(customer, request));"
                "CREATE INDEX IF NOT EXISTS orders_queue ON orders(stage, position, token);"
                "CREATE INDEX IF NOT EXISTS orders_history ON orders(customer, stage, token);")) {
        return store;
    }

    fprintf(stderr, "Could not open the canteen order database: %s\n",
        store == NULL ? "SQLite could not start" : sqlite3_errmsg(store));
    orders_close(store);
    return NULL;
}

void orders_close(OrderStore *store) {
    if (store != NULL) {
        sqlite3_close(store);
    }
}

static OrderResult finish_transaction(OrderStore *store, OrderResult result) {
    if (result == ORDER_OK) {
        if (execute(store, "COMMIT")) {
            return result;
        }
        result = ORDER_STORAGE_ERROR;
    }
    execute(store, "ROLLBACK");
    return result;
}

static Order read_order(sqlite3_stmt *statement) {
    Order order = {
        .token = sqlite3_column_int(statement, 0),
        .version = sqlite3_column_int(statement, 1),
        .stage = sqlite3_column_int(statement, 2),
        .items = (uint32_t)sqlite3_column_int(statement, 3),
        .total = sqlite3_column_int(statement, 4),
        .position = sqlite3_column_int64(statement, 5)
    };
    const unsigned char *customer = sqlite3_column_text(statement, 6);
    if (customer != NULL) {
        snprintf(order.customer, sizeof order.customer, "%s", (const char *)customer);
    }
    return order;
}

static bool read_orders(OrderStore *store, const char *sql, const char *customer, OrderBoard *board) {
    sqlite3_stmt *statement = NULL;
    int status = sqlite3_prepare_v2(store, sql, -1, &statement, NULL);
    if (status == SQLITE_OK && customer != NULL) {
        status = sqlite3_bind_text(statement, 1, customer, -1, NULL);
    }
    if (status == SQLITE_OK) {
        while ((status = sqlite3_step(statement)) == SQLITE_ROW) {
            Order *order = malloc(sizeof *order);
            if (order == NULL) {
                break;
            }
            *order = read_order(statement);
            append(&board->queues[order->stage], order);
        }
    }
    sqlite3_finalize(statement);
    return status == SQLITE_DONE;
}

static bool read_active(OrderStore *store, OrderBoard *board) {
    return read_orders(store, "SELECT " ORDER_COLUMNS
        " FROM orders WHERE stage IN (0, 1) ORDER BY stage, position, token", NULL, board);
}

bool orders_read(OrderStore *store, const char *customer, OrderBoard *board) {
    *board = (OrderBoard){0};
    if (!execute(store, "BEGIN")) {
        return false;
    }
    bool ok = read_active(store, board);
    if (ok && customer != NULL) {
        ok = read_orders(store, "SELECT " ORDER_COLUMNS
            " FROM orders WHERE customer=?1 AND stage=2 ORDER BY token DESC LIMIT 12", customer, board);
    }
    ok = finish_transaction(store, ok ? ORDER_OK : ORDER_STORAGE_ERROR) == ORDER_OK;
    if (!ok) {
        orders_free_board(board);
    }
    return ok;
}

static OrderResult previous_placement(OrderStore *store, const char *customer,
                                      const char *request, uint32_t items, int *token) {
    sqlite3_stmt *statement = NULL;
    OrderResult result = ORDER_STORAGE_ERROR;
    if (sqlite3_prepare_v2(store, "SELECT token, items FROM orders WHERE customer=?1 AND request=?2",
                           -1, &statement, NULL) == SQLITE_OK &&
            sqlite3_bind_text(statement, 1, customer, -1, NULL) == SQLITE_OK &&
            sqlite3_bind_text(statement, 2, request, -1, NULL) == SQLITE_OK) {
        int status = sqlite3_step(statement);
        if (status == SQLITE_ROW) {
            *token = sqlite3_column_int(statement, 0);
            result = (uint32_t)sqlite3_column_int(statement, 1) == items ? ORDER_OK : ORDER_CONFLICT;
        } else if (status == SQLITE_DONE) {
            result = ORDER_MISSING;
        }
    }
    sqlite3_finalize(statement);
    return result;
}

static OrderResult insert_order(OrderStore *store, const Order *order, const char *request, int *token) {
    sqlite3_stmt *statement = NULL;
    OrderResult result = ORDER_STORAGE_ERROR;
    if (sqlite3_prepare_v2(store,
            "INSERT INTO orders(customer,request,items,total,stage,position) VALUES(?1,?2,?3,?4,0,?5)",
            -1, &statement, NULL) == SQLITE_OK &&
            sqlite3_bind_text(statement, 1, order->customer, -1, NULL) == SQLITE_OK &&
            sqlite3_bind_text(statement, 2, request, -1, NULL) == SQLITE_OK &&
            sqlite3_bind_int(statement, 3, (int)order->items) == SQLITE_OK &&
            sqlite3_bind_int(statement, 4, order->total) == SQLITE_OK &&
            sqlite3_bind_int64(statement, 5, order->position) == SQLITE_OK &&
            sqlite3_step(statement) == SQLITE_DONE) {
        *token = (int)sqlite3_last_insert_rowid(store);
        result = ORDER_OK;
    }
    sqlite3_finalize(statement);
    return result;
}

OrderResult orders_place(OrderStore *store, const char *customer, const char *request,
                         uint32_t items, int *token) {
    if (!execute(store, "BEGIN IMMEDIATE")) {
        return ORDER_STORAGE_ERROR;
    }

    OrderResult result = previous_placement(store, customer, request, items, token);
    if (result != ORDER_MISSING) {
        return finish_transaction(store, result);
    }

    OrderBoard board = {0};
    result = ORDER_STORAGE_ERROR;
    if (read_active(store, &board)) {
        OrderQueue *queue = &board.queues[ORDER_QUEUED];
        Order *order = calloc(1, sizeof *order);
        if (order != NULL) {
            snprintf(order->customer, sizeof order->customer, "%s", customer);
            order->items = items;
            for (int id = 0; id < MENU_SIZE; ++id) {
                if (items & item_bit(id)) {
                    order->total += menu[id].price;
                }
            }
            order->position = queue->tail == NULL ? 0 : queue->tail->position + 1;
            append(queue, order);
            result = insert_order(store, order, request, token);
        }
    }
    orders_free_board(&board);
    return finish_transaction(store, result);
}

static OrderResult lookup_order(OrderStore *store, int token, Order *order) {
    sqlite3_stmt *statement = NULL;
    OrderResult result = ORDER_STORAGE_ERROR;
    if (sqlite3_prepare_v2(store, "SELECT " ORDER_COLUMNS " FROM orders WHERE token=?1",
                           -1, &statement, NULL) == SQLITE_OK &&
            sqlite3_bind_int(statement, 1, token) == SQLITE_OK) {
        int status = sqlite3_step(statement);
        if (status == SQLITE_ROW) {
            *order = read_order(statement);
            result = ORDER_OK;
        } else if (status == SQLITE_DONE) {
            result = ORDER_MISSING;
        }
    }
    sqlite3_finalize(statement);
    return result;
}

static OrderResult save_move(OrderStore *store, const Order *order) {
    sqlite3_stmt *statement = NULL;
    bool ok = sqlite3_prepare_v2(store,
        "UPDATE orders SET stage=?1,position=?2,version=version+1 WHERE token=?3",
        -1, &statement, NULL) == SQLITE_OK &&
        sqlite3_bind_int(statement, 1, order->stage) == SQLITE_OK &&
        sqlite3_bind_int64(statement, 2, order->position) == SQLITE_OK &&
        sqlite3_bind_int(statement, 3, order->token) == SQLITE_OK &&
        sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    return ok ? ORDER_OK : ORDER_STORAGE_ERROR;
}

static OrderResult move_order(OrderStore *store, OrderBoard *board, OrderAction action,
                              OrderStage from, OrderStage to, int token) {
    OrderQueue *source = &board->queues[from];
    OrderQueue *destination = &board->queues[to];
    Order *order = find_order(source, token);
    if (order == NULL) {
        return ORDER_STORAGE_ERROR;
    }
    if (action == ORDER_COOK_NEXT && order != source->head) {
        return ORDER_CONFLICT;
    }
    if (action == ORDER_MOVE_FIRST && order == source->head) {
        return ORDER_OK;
    }

    unlink_order(source, order);
    order->stage = to;
    if (action == ORDER_MOVE_FIRST) {
        order->position = destination->head->position - 1;
        prepend(destination, order);
    } else {
        order->position = destination->tail == NULL ? 0 : destination->tail->position + 1;
        append(destination, order);
    }
    OrderResult result = save_move(store, order);
    if (result == ORDER_OK) {
        ++order->version;
    }
    return result;
}

OrderResult orders_change(OrderStore *store, OrderAction action, int token, int version,
                          const char *customer, OrderBoard *updated) {
    static const struct {
        OrderStage from;
        OrderStage to;
    } moves[] = {
        [ORDER_COOK_NEXT] = {ORDER_QUEUED, ORDER_READY},
        [ORDER_COOK] = {ORDER_QUEUED, ORDER_READY},
        [ORDER_MOVE_FIRST] = {ORDER_QUEUED, ORDER_QUEUED},
        [ORDER_RETURN] = {ORDER_READY, ORDER_QUEUED},
        [ORDER_COLLECT] = {ORDER_READY, ORDER_COLLECTED}
    };
    OrderStage from = moves[action].from;
    OrderStage to = moves[action].to;

    if (!execute(store, "BEGIN IMMEDIATE")) {
        return ORDER_STORAGE_ERROR;
    }
    Order ticket;
    OrderResult result = lookup_order(store, token, &ticket);
    if (result == ORDER_OK && action == ORDER_COLLECT && strcmp(ticket.customer, customer) != 0) {
        result = ORDER_MISSING;
    }
    if (result == ORDER_OK && (ticket.stage != from || ticket.version != version)) {
        result = ORDER_CONFLICT;
    }
    OrderBoard board = {0};
    if (result == ORDER_OK) {
        result = read_active(store, &board)
            ? move_order(store, &board, action, from, to, token)
            : ORDER_STORAGE_ERROR;
    }
    result = finish_transaction(store, result);
    if (result == ORDER_OK && updated != NULL) {
        *updated = board;
    } else {
        orders_free_board(&board);
    }
    return result;
}

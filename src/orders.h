#ifndef ORDERS_H
#define ORDERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { ORDER_KEY_SIZE = 32 };

typedef struct sqlite3 OrderStore;

typedef enum {
    ORDER_QUEUED,
    ORDER_READY,
    ORDER_COLLECTED,
    ORDER_STAGE_COUNT
} OrderStage;

typedef enum {
    ORDER_COOK_NEXT,
    ORDER_COOK,
    ORDER_MOVE_FIRST,
    ORDER_RETURN,
    ORDER_COLLECT
} OrderAction;

typedef enum {
    ORDER_OK,
    ORDER_MISSING,
    ORDER_CONFLICT,
    ORDER_STORAGE_ERROR
} OrderResult;

typedef struct Order {
    struct Order *previous;
    struct Order *next;
    int token;
    int version;
    OrderStage stage;
    uint32_t items;
    int total;
    int64_t position;
    char customer[ORDER_KEY_SIZE + 1];
} Order;

typedef struct {
    Order *head;
    Order *tail;
    size_t count;
} OrderQueue;

typedef struct {
    OrderQueue queues[ORDER_STAGE_COUNT];
} OrderBoard;

OrderStore *orders_open(const char *path);
void orders_close(OrderStore *store);
bool orders_read(OrderStore *store, const char *customer, OrderBoard *board);
void orders_free_board(OrderBoard *board);
OrderResult orders_place(OrderStore *store, const char *customer, const char *request,
                         uint32_t items, int *token);
OrderResult orders_change(OrderStore *store, OrderAction action, int token, int version,
                          const char *customer, OrderBoard *updated);

#endif

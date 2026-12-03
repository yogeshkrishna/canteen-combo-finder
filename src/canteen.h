#ifndef CANTEEN_H
#define CANTEEN_H

#include <stdbool.h>
#include <stdint.h>

enum { MENU_SIZE = 20, MAX_BUDGET = 999999, MENU_MASK = (1u << MENU_SIZE) - 1u, COMBO_PAGE_SIZE = 48 };

typedef struct {
    const char *name;
    const char *category;
    const char *icon;
    int price;
} MenuItem;

typedef enum {
    COMBO_FOUND,
    COMBO_NO_MATCH,
    COMBO_LOCK_COUNT,
    COMBO_LOCK_BUDGET,
    COMBO_OUT_OF_MEMORY
} ComboStatus;

typedef struct {
    ComboStatus status;
    int total;
    int minimum;
    int locked_count;
    uint32_t items;
    uint32_t matches;
    bool more;
} Combo;

typedef struct {
    uint32_t items;
    int total;
} ComboChoice;

typedef struct {
    uint32_t offset;
    int count;
    ComboChoice choices[COMBO_PAGE_SIZE];
} ComboPage;

typedef struct {
    int rows;
    int columns;
    int step;
    int locked_total;
    uint32_t *ways;
} KnapsackTable;

extern const MenuItem menu[MENU_SIZE];

uint32_t item_bit(int id);
// An optional table exposes the final count-by-total layer. The caller frees table->ways.
Combo find_combo(int budget, int count, uint32_t locked, uint32_t cursor, KnapsackTable *table);
Combo find_combo_page(int budget, int count, uint32_t locked, ComboPage *page);

#endif

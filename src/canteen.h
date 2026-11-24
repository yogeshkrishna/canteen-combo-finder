#ifndef CANTEEN_H
#define CANTEEN_H

#include <stdbool.h>

enum { MENU_SIZE = 20, MAX_BUDGET = 999999 };

typedef struct {
    const char *name;
    const char *category;
    const char *icon;
    int price;
} MenuItem;

typedef struct {
    int total;
    int item_ids[MENU_SIZE];
} Combo;

extern const MenuItem menu[MENU_SIZE];

bool find_combo(int budget, int count, Combo *best);
int minimum_budget(int count);

#endif

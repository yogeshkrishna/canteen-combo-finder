#include "canteen.h"

#include <string.h>

const MenuItem menu[MENU_SIZE] = {
    {"Samosa",           "snacks", "🥟", 20},
    {"Veg Puff",         "snacks", "🥐", 30},
    {"Vada Pav",         "snacks", "🍔", 35},
    {"Grilled Sandwich", "snacks", "🥪", 55},
    {"Paneer Roll",      "snacks", "🌯", 65},
    {"Idli Plate",       "mains",  "🍥", 35},
    {"Poha",             "mains",  "🥣", 40},
    {"Masala Dosa",      "mains",  "🫓", 70},
    {"Chole Bhature",    "mains",  "🍛", 80},
    {"Veg Fried Rice",   "mains",  "🍚", 90},
    {"Gulab Jamun",      "sweets", "🧆", 25},
    {"Banana Cake",      "sweets", "🍰", 35},
    {"Ice Cream",        "sweets", "🍦", 40},
    {"Brownie",          "sweets", "🍫", 50},
    {"Fruit Bowl",       "sweets", "🍓", 55},
    {"Chai",             "drinks", "🍵", 15},
    {"Filter Coffee",    "drinks", "☕", 25},
    {"Lime Soda",        "drinks", "🍋", 30},
    {"Mango Lassi",      "drinks", "🥭", 55},
    {"Cold Coffee",      "drinks", "🧋", 60},
};

typedef struct {
    int budget;
    int count;
    int picked[MENU_SIZE];
    Combo *best;
} ComboSearch;

static void search_combos(ComboSearch *search, int start, int depth, int total) {
    int remaining = search->count - depth;
    if (remaining == 0) {
        if (total > search->best->total) {
            search->best->total = total;
            memcpy(search->best->item_ids, search->picked,
                   (size_t)search->count * sizeof search->picked[0]);
        }
        return;
    }

    // Keep enough items available to complete the combo.
    for (int id = start; id <= MENU_SIZE - remaining; ++id) {
        int next_total = total + menu[id].price;
        if (next_total > search->budget) {
            continue;
        }
        search->picked[depth] = id;
        search_combos(search, id + 1, depth + 1, next_total);
        if (search->best->total == search->budget) {
            return;
        }
    }
}

bool find_combo(int budget, int count, Combo *best) {
    *best = (Combo){.total = -1};
    if (budget < 0 || budget > MAX_BUDGET || count < 1 || count > MENU_SIZE) {
        return false;
    }

    ComboSearch search = {.budget = budget, .count = count, .best = best};
    search_combos(&search, 0, 0, 0);
    return best->total >= 0;
}

int minimum_budget(int count) {
    int prices[MENU_SIZE];
    for (int index = 0; index < MENU_SIZE; ++index) {
        int position = index;
        while (position > 0 && prices[position - 1] > menu[index].price) {
            prices[position] = prices[position - 1];
            --position;
        }
        prices[position] = menu[index].price;
    }

    int total = 0;
    for (int index = 0; index < count; ++index) {
        total += prices[index];
    }
    return total;
}

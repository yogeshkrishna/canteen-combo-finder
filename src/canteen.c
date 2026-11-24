#include "canteen.h"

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
    int available[MENU_SIZE];
    int available_count;
    uint32_t cursor;
    int best_total;
    int best_count;
    uint32_t first;
    uint32_t next;
} ComboSearch;

uint32_t item_bit(int id) {
    // Earlier dishes have higher bits, so search order is descending mask order.
    return UINT32_C(1) << (MENU_SIZE - 1 - id);
}

static void record_combo(ComboSearch *search, int total, uint32_t items) {
    if (total < search->best_total) {
        return;
    }
    if (total > search->best_total) {
        search->best_total = total;
        search->best_count = 0;
        search->first = items;
        search->next = 0;
    }
    ++search->best_count;
    if (items < search->cursor && search->next == 0) {
        search->next = items;
    }
}

static void search_combos(ComboSearch *search, int start, int remaining, int total, uint32_t items) {
    if (remaining == 0) {
        record_combo(search, total, items);
        return;
    }

    // Keep enough items available to complete the combo.
    for (int index = start; index <= search->available_count - remaining; ++index) {
        int id = search->available[index];
        int next_total = total + menu[id].price;
        if (next_total > search->budget) {
            continue;
        }
        search_combos(search, index + 1, remaining - 1, next_total, items | item_bit(id));
        // An exact price is optimal. Keep looking only if the next tied combo is still unknown.
        if (search->best_total == search->budget && search->best_count > 1 &&
                (search->cursor == 0 || search->next != 0)) {
            return;
        }
    }
}

static int cheapest_items(const ComboSearch *search, int count) {
    int prices[MENU_SIZE];
    for (int index = 0; index < search->available_count; ++index) {
        int price = menu[search->available[index]].price;
        int position = index;
        while (position > 0 && prices[position - 1] > price) {
            prices[position] = prices[position - 1];
            --position;
        }
        prices[position] = price;
    }

    int total = 0;
    for (int index = 0; index < count; ++index) {
        total += prices[index];
    }
    return total;
}

Combo find_combo(int budget, int count, uint32_t locked, uint32_t cursor) {
    Combo result = {0};
    ComboSearch search = {.budget = budget, .cursor = cursor, .best_total = -1};
    int locked_total = 0;
    for (int id = 0; id < MENU_SIZE; ++id) {
        if (locked & item_bit(id)) {
            locked_total += menu[id].price;
            ++result.locked_count;
        } else {
            search.available[search.available_count++] = id;
        }
    }

    int remaining = count - result.locked_count;
    if (remaining < 0) {
        result.status = COMBO_LOCK_COUNT;
    } else if (locked_total > budget) {
        result.status = COMBO_LOCK_BUDGET;
        result.minimum = locked_total;
    } else {
        search_combos(&search, 0, remaining, locked_total, locked);
        if (search.best_total < 0) {
            result.status = COMBO_NO_MATCH;
            result.minimum = locked_total + cheapest_items(&search, remaining);
        } else {
            result.status = COMBO_FOUND;
            result.total = search.best_total;
            result.items = search.next ? search.next : search.first;
            result.more = search.best_count > 1;
        }
    }
    return result;
}

#include "canteen.h"

#include <stdlib.h>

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

uint32_t item_bit(int id) {
    // Earlier menu entries have higher bits, so larger masks come first in menu order.
    return UINT32_C(1) << (MENU_SIZE - 1 - id);
}

static int price_gcd(int left, int right) {
    while (right != 0) {
        int remainder = left % right;
        left = right;
        right = remainder;
    }
    return left;
}

static uint32_t *ways_row(const KnapsackTable *table, int start, int count) {
    return table->ways + ((size_t)start * table->rows + count) * table->columns;
}

static uint32_t ways_with_item(const KnapsackTable *table, int start, int count, int sum, int price) {
    if (count == 0 || sum < price) {
        return 0;
    }
    return ways_row(table, start + 1, count - 1)[sum - price];
}

static void fill_knapsack(KnapsackTable *table, const int available[], int available_count) {
    // ways[start][count][sum] counts trays using the menu entries from start onward.
    ways_row(table, available_count, 0)[0] = 1;
    for (int start = available_count - 1; start >= 0; --start) {
        ways_row(table, start, 0)[0] = 1;
        int price = menu[available[start]].price / table->step;
        for (int count = 1; count < table->rows && count <= available_count - start; ++count) {
            uint32_t *current = ways_row(table, start, count);
            const uint32_t *skip = ways_row(table, start + 1, count);
            const uint32_t *take = ways_row(table, start + 1, count - 1);
            for (int sum = 0; sum < table->columns; ++sum) {
                current[sum] = skip[sum] + (sum >= price ? take[sum - price] : 0);
            }
        }
    }
}

static uint32_t rank_after_cursor(const KnapsackTable *table, int count, int sum,
                                  uint32_t locked, uint32_t cursor) {
    // Count the optimal masks at or above the cursor, including a matching cursor.
    uint32_t rank = 0;
    int start = 0;
    for (int id = 0; id < MENU_SIZE; ++id) {
        uint32_t bit = item_bit(id);
        bool cursor_has_item = (cursor & bit) != 0;
        if (locked & bit) {
            if (!cursor_has_item) {
                return rank + ways_row(table, start, count)[sum];
            }
            continue;
        }

        int price = menu[id].price / table->step;
        uint32_t take = ways_with_item(table, start, count, sum, price);
        if (cursor_has_item) {
            if (take == 0) {
                return rank;
            }
            --count;
            sum -= price;
        } else {
            rank += take;
        }
        ++start;
    }
    return rank + ways_row(table, start, count)[sum];
}

static uint32_t tray_at_rank(const KnapsackTable *table, const int available[],
                             int available_count, int count, int sum, uint32_t items,
                             uint32_t rank) {
    for (int start = 0; start < available_count && count > 0; ++start) {
        int id = available[start];
        int price = menu[id].price / table->step;
        uint32_t take = ways_with_item(table, start, count, sum, price);
        if (rank < take) {
            items |= item_bit(id);
            --count;
            sum -= price;
        } else {
            rank -= take;
        }
    }
    return items;
}

static int cheapest_items(const int available[], int available_count, int count) {
    int prices[MENU_SIZE];
    for (int index = 0; index < available_count; ++index) {
        int price = menu[available[index]].price;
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

Combo find_combo(int budget, int count, uint32_t locked, uint32_t cursor, KnapsackTable *table) {
    if (table != NULL) {
        *table = (KnapsackTable){0};
    }

    Combo result = {0};
    int available[MENU_SIZE];
    int available_count = 0;
    int available_total = 0;
    int step = 0;
    int locked_total = 0;
    for (int id = 0; id < MENU_SIZE; ++id) {
        if (locked & item_bit(id)) {
            locked_total += menu[id].price;
            ++result.locked_count;
        } else {
            available[available_count++] = id;
            available_total += menu[id].price;
            step = price_gcd(step, menu[id].price);
        }
    }

    int remaining = count - result.locked_count;
    if (remaining < 0) {
        result.status = COMBO_LOCK_COUNT;
        return result;
    }
    if (locked_total > budget) {
        result.status = COMBO_LOCK_BUDGET;
        result.minimum = locked_total;
        return result;
    }

    int capacity = budget - locked_total;
    if (remaining == 0) {
        capacity = 0;
    } else if (capacity > available_total) {
        capacity = available_total;
    }
    KnapsackTable dp = {.rows = remaining + 1, .step = step ? step : 1, .locked_total = locked_total};
    dp.columns = capacity / dp.step + 1;
    size_t cells = (size_t)(available_count + 1) * dp.rows * dp.columns;
    dp.ways = calloc(cells, sizeof *dp.ways);
    if (dp.ways == NULL) {
        result.status = COMBO_OUT_OF_MEMORY;
        return result;
    }

    fill_knapsack(&dp, available, available_count);
    const uint32_t *final_row = ways_row(&dp, 0, remaining);
    int best = dp.columns - 1;
    while (best >= 0 && final_row[best] == 0) {
        --best;
    }
    if (best < 0) {
        result.status = COMBO_NO_MATCH;
        result.minimum = locked_total + cheapest_items(available, available_count, remaining);
    } else {
        uint32_t ways = final_row[best];
        uint32_t rank = cursor ? rank_after_cursor(&dp, remaining, best, locked, cursor) : 0;
        result.status = COMBO_FOUND;
        result.total = locked_total + best * dp.step;
        result.items = tray_at_rank(&dp, available, available_count, remaining, best,
                                    locked, rank % ways);
        result.more = ways > 1;
    }

    if (table != NULL) {
        *table = dp;
    } else {
        free(dp.ways);
    }
    return result;
}

import { setupOrders } from "./orders.js";

const stalls = [
    { id: "snacks", name: "Snacks" },
    { id: "mains", name: "Mains" },
    { id: "sweets", name: "Sweets" },
    { id: "drinks", name: "Drinks" },
];

const form = document.querySelector("#combo-form");
const budgetInput = document.querySelector("#budget");
const countInput = document.querySelector("#count");
const less = document.querySelector("#less");
const more = document.querySelector("#more");
const findButton = document.querySelector("#find-combo");
const placeButton = document.querySelector("#place-order");
const market = document.querySelector("#market");
const marketHeading = document.querySelector("#menu-heading");
const marketToggle = document.querySelector("#menu-count");
const menuGrid = document.querySelector("#menu-grid");
const menuTabs = document.querySelector("#menu-tabs");
const knapsackPanel = document.querySelector("#knapsack-panel");
const knapsackHeader = document.querySelector("#knapsack-header");
const knapsackCount = document.querySelector("#knapsack-count");
const knapsackBudget = document.querySelector("#knapsack-budget");
const knapsackResultLabel = document.querySelector("#knapsack-result-label");
const knapsackResultPrice = document.querySelector("#knapsack-result-price");
const knapsackStatus = document.querySelector("#knapsack-status");
const knapsackScroll = document.querySelector("#knapsack-scroll");
const knapsackKey = document.querySelector("#knapsack-key");
const ticket = document.querySelector("#ticket");
const ticketHeading = document.querySelector("#ticket-heading");
const receipt = document.querySelector("#receipt");
const receiptStatus = document.querySelector("#receipt-status");
const trayDishes = document.querySelector("#tray-dishes");
const clearLocks = document.querySelector("#clear-locks");
const anotherCombo = document.querySelector("#another-combo");
const comboPicker = document.querySelector("#combo-picker");
const comboPickerBack = document.querySelector("#combo-picker-back");
const comboPickerStatus = document.querySelector("#combo-picker-status");
const comboPickerScroll = document.querySelector("#combo-picker-scroll");
const comboChoices = document.querySelector("#combo-choices");
const comboLoadMore = document.querySelector("#combo-load-more");
const comboHoldTime = 1000;

const formatter = new Intl.NumberFormat("en-IN");
const rupees = (amount) => `₹${formatter.format(amount)}`;
const rows = new Map();
const locked = new Set();
let menu;
let itemLimit = Number(countInput.max);
let maxBudget = 999999;
let currentStall = stalls[0].id;
let search;
let menuRequest;
let currentCombo;
let knapsackRequest;
let picker;
let comboHold;
let suppressTrayClick = false;

function node(tag, className, content) {
    const element = document.createElement(tag);
    element.className = className;
    if (content !== undefined) {
        element.textContent = content;
    }
    return element;
}

function switchStall(id) {
    currentStall = id;
    for (const card of menuGrid.querySelectorAll(".stall")) {
        card.dataset.active = String(card.dataset.stall === currentStall);
    }
    for (const tab of menuTabs.children) {
        tab.setAttribute("aria-pressed", String(tab.dataset.stall === currentStall));
    }
}

function renderMenu(items) {
    rows.clear();
    menuGrid.replaceChildren();
    menuTabs.replaceChildren();
    for (const stall of stalls) {
        const tab = node("button", "menu-tab", stall.name);
        tab.type = "button";
        tab.dataset.stall = stall.id;
        tab.setAttribute("aria-controls", `stall-${stall.id}`);
        tab.addEventListener("click", () => switchStall(stall.id));
        menuTabs.append(tab);

        const card = node("section", "stall");
        card.id = `stall-${stall.id}`;
        card.dataset.stall = stall.id;
        const heading = node("h3", "stall-heading", stall.name);
        const list = node("ul", "dish-list");
        list.setAttribute("aria-label", stall.name);

        for (const item of items.filter((dish) => dish.category === stall.id)) {
            const row = node("li", "dish");
            const icon = node("span", "dish-icon", item.icon);
            icon.setAttribute("aria-hidden", "true");
            const name = node("span", "dish-name", item.name);
            const price = node("span", "dish-price", rupees(item.price));
            const picked = node("span", "picked", "✓");
            picked.setAttribute("aria-label", "On your tray");
            picked.hidden = true;
            const lock = node("button", "dish-lock");
            lock.type = "button";
            lock.setAttribute("aria-label", `Lock ${item.name}`);
            lock.setAttribute("aria-pressed", "false");
            lock.title = `Lock ${item.name}`;
            const lockIcon = node("span", "lock-icon");
            lockIcon.setAttribute("aria-hidden", "true");
            lock.append(lockIcon);
            lock.addEventListener("click", (event) => {
                if (event.detail <= 1) {
                    toggleLock(item.id);
                }
            });
            row.addEventListener("dblclick", (event) => {
                if (!lock.contains(event.target)) {
                    toggleLock(item.id);
                }
            });
            const cost = node("span", "dish-cost");
            cost.append(picked, price);
            row.append(icon, name, cost, lock);
            list.append(row);
            rows.set(item.id, { row, item, picked, lock });
        }
        card.append(heading, list);
        menuGrid.append(card);
    }
    switchStall(currentStall);
}

async function fetchJson(path, options) {
    const response = await fetch(path, options);
    const payload = await response.json();
    if (!response.ok) {
        throw new Error(payload.error ?? `Request failed with status ${response.status}`);
    }
    return payload;
}

async function loadMenu() {
    if (menu) {
        return;
    }
    if (!menuRequest) {
        menuRequest = fetchJson("/api/menu").then((data) => {
            renderMenu(data.items);
            menu = data.items;
            itemLimit = menu.length;
            maxBudget = data.maxBudget;
            countInput.max = itemLimit;
            if (knapsackPanel.hidden) {
                marketToggle.textContent = `${itemLimit} items`;
            }
            updateStepper();
        }).finally(() => {
            menuRequest = undefined;
        });
    }
    await menuRequest;
}

function trayPick(id) {
    const item = rows.get(id).item;
    const isLocked = locked.has(id);
    const pick = node("li", "receipt-pick");
    pick.classList.toggle("is-locked", isLocked);
    const label = isLocked ? `${item.name}, locked` : item.name;
    pick.setAttribute("aria-label", label);
    pick.title = `${label} · ${rupees(item.price)}`;
    const symbol = node("span", "receipt-symbol", item.icon);
    symbol.setAttribute("aria-hidden", "true");
    const name = node("span", "receipt-dish", item.name);
    if (isLocked) {
        const lockIcon = node("span", "lock-icon");
        lockIcon.setAttribute("aria-hidden", "true");
        name.prepend(lockIcon);
    }
    pick.append(symbol, name, node("span", "receipt-price", rupees(item.price)));
    return pick;
}

function paintPicks(reveal = false) {
    const ids = currentCombo?.ids ?? [...locked];
    const selected = new Set(ids);
    const selectedStalls = new Set();
    for (const [id, { row, item, picked, lock }] of rows) {
        const isPicked = selected.has(id);
        const isLocked = locked.has(id);
        row.classList.toggle("is-picked", isPicked && !isLocked);
        row.classList.toggle("is-locked", isLocked);
        picked.hidden = !isPicked || isLocked;
        lock.setAttribute("aria-pressed", String(isLocked));
        lock.title = `${isLocked ? "Unlock" : "Lock"} ${item.name}`;
        if (isPicked) {
            selectedStalls.add(item.category);
        }
    }
    for (const tab of menuTabs.children) {
        tab.classList.toggle("has-picks", selectedStalls.has(tab.dataset.stall));
    }

    trayDishes.hidden = ids.length === 0;
    trayDishes.classList.toggle("compact-picks", ids.length > 3);
    trayDishes.replaceChildren(...ids.map(trayPick));
    clearLocks.hidden = locked.size < 2;
    anotherCombo.hidden = !(currentCombo?.more || currentCombo?.matches > 1);
    placeButton.hidden = !currentCombo || Boolean(picker);

    if (reveal && ids.length && !selectedStalls.has(currentStall)) {
        switchStall(rows.get(ids[0]).item.category);
    }
}

function showMessage(state, title, detail) {
    ticket.dataset.state = state;
    receiptStatus.replaceChildren(node("p", "receipt-message", title));
    if (detail) {
        receiptStatus.append(node("p", "receipt-detail", detail));
    }
}

function showCombo(result) {
    currentCombo = result;
    ticket.dataset.state = "found";
    const figures = node("div", "receipt-figures");
    figures.setAttribute("aria-hidden", "true");
    const total = node("span", "receipt-total", rupees(result.total));
    const left = node("span", "receipt-left", `${rupees(result.left)} left`);
    const spent = node("span", "receipt-spent");
    spent.append(total, node("span", "receipt-caption", "total"));
    figures.append(spent, left);
    const summary = node("span", "sr-only", rupees(result.total) + " total. " + rupees(result.left) + " left.");
    receiptStatus.replaceChildren(summary, figures);
    paintPicks(true);
    revealKnapsackHit();
}

function readBudget() {
    const budget = Number(budgetInput.value);
    return /^\d{1,6}$/.test(budgetInput.value) && budget <= maxBudget ? budget : null;
}

function readCount() {
    const count = Number(countInput.value);
    return /^\d{1,2}$/.test(countInput.value) && count >= 1 && count <= itemLimit ? count : null;
}

function comboParams(budget, count) {
    const params = new URLSearchParams({ budget, count });
    if (locked.size) {
        params.set("locked", [...locked].join(","));
    }
    return params;
}

function stopComboHold() {
    window.clearTimeout(comboHold?.timer);
    comboHold = undefined;
    anotherCombo.classList.remove("is-holding");
}

function closeComboPicker(restoreFocus = false) {
    stopComboHold();
    if (!picker) {
        return;
    }
    picker.controller.abort();
    picker = undefined;
    comboPicker.hidden = true;
    comboPickerBack.hidden = true;
    receipt.hidden = false;
    ticket.removeAttribute("data-browsing");
    ticketHeading.textContent = "On your tray";
    anotherCombo.setAttribute("aria-expanded", "false");
    placeButton.hidden = !currentCombo;
    comboChoices.replaceChildren();
    if (restoreFocus) {
        anotherCombo.focus({ preventScroll: true });
    }
}

function comboChoiceRow(choice) {
    const row = node("li", "combo-choice-row");
    const button = node("button", "combo-choice");
    button.type = "button";
    if (choice.cursor === currentCombo.cursor) {
        button.setAttribute("aria-current", "true");
    }
    const names = choice.ids.map((id) => rows.get(id).item.name).join(" · ");
    button.append(node("span", "combo-choice-dishes", names),
        node("strong", "combo-choice-price", rupees(choice.total)));
    button.addEventListener("click", () => {
        const { budget } = picker;
        const { matches, more } = currentCombo;
        showCombo({ ...choice, left: budget - choice.total, matches, more });
        closeComboPicker(true);
    });
    row.append(button);
    return row;
}

async function loadComboPage() {
    const active = picker;
    if (!active || active.loading || active.offset >= active.matches) {
        return;
    }
    active.loading = true;
    comboLoadMore.setAttribute("aria-disabled", "true");
    comboLoadMore.textContent = "Loading…";
    const params = new URLSearchParams(active.params);
    params.set("offset", active.offset);
    try {
        const page = await fetchJson(`/api/combos?${params}`, { signal: active.controller.signal });
        if (active.controller.signal.aborted) {
            return;
        }
        if (page.matches !== active.matches || !page.choices.length) {
            throw new Error("The matching trays changed");
        }
        const added = page.choices.map(comboChoiceRow);
        comboChoices.append(...added);
        active.offset += added.length;
        active.failed = false;
        comboPickerStatus.textContent = `${formatter.format(active.matches)} matches`;
        if (document.activeElement === comboLoadMore) {
            added[0].firstElementChild.focus();
        }
        comboLoadMore.hidden = active.offset >= active.matches;
        comboLoadMore.textContent = "Load more";
    } catch {
        if (!active.controller.signal.aborted) {
            active.failed = true;
            comboPickerStatus.textContent = active.offset ? "Couldn’t load more combos." : "Couldn’t load combos.";
            comboLoadMore.hidden = false;
            comboLoadMore.textContent = "Try again";
        }
    } finally {
        if (picker === active) {
            active.loading = false;
            comboLoadMore.removeAttribute("aria-disabled");
        }
    }
}

function openComboPicker() {
    if (picker || search || placeButton.disabled || !(currentCombo?.matches > 1)) {
        return;
    }
    const budget = readBudget();
    picker = {
        budget,
        params: comboParams(budget, readCount()),
        controller: new AbortController(),
        matches: currentCombo.matches,
        offset: 0,
        loading: false,
        failed: false
    };
    ticket.setAttribute("data-browsing", "");
    ticketHeading.textContent = "Choose a combo";
    anotherCombo.setAttribute("aria-expanded", "true");
    receipt.hidden = true;
    placeButton.hidden = true;
    comboPicker.hidden = false;
    comboPickerBack.hidden = false;
    comboLoadMore.hidden = true;
    comboPickerStatus.textContent = "Loading combos…";
    comboPickerScroll.scrollTop = 0;
    comboPickerScroll.focus({ preventScroll: true });
    loadComboPage();
}

function showKnapsackStatus(message) {
    knapsackStatus.textContent = message;
    knapsackStatus.hidden = false;
    knapsackHeader.hidden = true;
    knapsackScroll.hidden = true;
    knapsackKey.hidden = true;
}

function revealKnapsackHit() {
    if (knapsackPanel.hidden || knapsackScroll.hidden) {
        return;
    }
    const hit = knapsackScroll.querySelector(".knapsack-hit");
    if (hit) {
        const cell = hit.getBoundingClientRect();
        const frame = knapsackScroll.getBoundingClientRect();
        const left = knapsackScroll.scrollLeft + cell.right - frame.left - knapsackScroll.clientWidth;
        const top = knapsackScroll.scrollTop + cell.bottom - frame.top - knapsackScroll.clientHeight;
        knapsackScroll.scrollTo(Math.max(0, left), Math.max(0, top));
    }
}

function renderKnapsack(report, budget) {
    const extra = report.ways.length - 1;
    const hasBest = report.best !== null;
    const dishCount = extra === 1 ? "1 dish" : `${extra} dishes`;
    knapsackCount.textContent = report.lockedTotal ? `${dishCount} to add` : dishCount;
    const capacity = rupees(budget - report.lockedTotal);
    knapsackBudget.textContent = report.lockedTotal ? `${capacity} after locks` : `${capacity} budget`;
    knapsackResultLabel.textContent = hasBest ? "Best subtotal" : "Minimum budget";
    knapsackResultPrice.textContent = rupees(hasBest ? report.best : report.minimum);
    knapsackHeader.dataset.best = String(hasBest);
    knapsackKey.dataset.best = String(hasBest);

    const table = node("table", "knapsack-table");
    const caption = node("caption", "sr-only", "Number of combinations by exact dish count and subtotal");
    const head = document.createElement("thead");
    const titles = head.insertRow();
    const axis = node("th", "knapsack-axis", "Dishes");
    axis.scope = "col";
    titles.append(axis);
    for (let column = 0; column < report.ways[0].length; column++) {
        const title = node("th", "knapsack-amount", rupees(column * report.step));
        title.scope = "col";
        titles.append(title);
    }

    const body = document.createElement("tbody");
    for (const [count, ways] of report.ways.entries()) {
        const row = body.insertRow();
        row.classList.toggle("knapsack-target", count === extra);
        const label = node("th", "knapsack-axis", count);
        label.scope = "row";
        row.append(label);
        for (const [column, combinations] of ways.entries()) {
            const cell = node("td", "knapsack-value", combinations);
            if (count === extra && hasBest && column * report.step === report.best) {
                cell.classList.add("knapsack-hit");
                cell.setAttribute("aria-label", `${combinations} ways, best fit`);
            } else if (combinations > 0) {
                cell.classList.add("knapsack-reachable");
            }
            row.append(cell);
        }
    }
    table.append(caption, head, body);
    knapsackScroll.replaceChildren(table);
    knapsackStatus.hidden = true;
    knapsackHeader.hidden = false;
    knapsackScroll.hidden = false;
    knapsackKey.hidden = false;

    // Reveal the winning cell by moving only the table's scroll area.
    knapsackScroll.scrollTo(0, 0);
    revealKnapsackHit();
}

async function refreshKnapsack() {
    if (knapsackPanel.hidden) {
        return;
    }
    knapsackRequest?.abort();
    knapsackRequest = undefined;

    const budget = readBudget();
    const count = readCount();
    if (budget === null || count === null) {
        showKnapsackStatus("Enter a valid budget and item count to see the table.");
        return;
    }

    const controller = new AbortController();
    knapsackRequest = controller;
    showKnapsackStatus("Filling the table…");
    try {
        const report = await fetchJson(`/api/knapsack?${comboParams(budget, count)}`, { signal: controller.signal });
        if (controller.signal.aborted) {
            return;
        }
        if (report.reason === "locked-count") {
            showKnapsackStatus(`${report.lockedCount} dishes are locked. Increase Items or unlock a dish.`);
        } else if (report.reason === "locked-budget") {
            showKnapsackStatus(`Locked dishes cost ${rupees(report.minimum)}. Raise the budget or unlock a dish.`);
        } else {
            renderKnapsack(report, budget);
        }
    } catch {
        if (!controller.signal.aborted) {
            showKnapsackStatus("Couldn’t load the table. Try opening it again.");
        }
    } finally {
        if (knapsackRequest === controller) {
            knapsackRequest = undefined;
        }
    }
}

function toggleKnapsack() {
    const open = knapsackPanel.hidden;
    market.classList.toggle("showing-knapsack", open);
    marketHeading.textContent = open ? "Knapsack table" : "Canteen menu";
    marketToggle.textContent = open ? "Back to menu" : `${itemLimit} items`;
    marketToggle.title = open ? "Show the canteen menu" : "Show the knapsack table";
    marketToggle.setAttribute("aria-expanded", String(open));
    knapsackPanel.hidden = !open;
    menuGrid.hidden = open;
    menuTabs.hidden = open;
    if (open) {
        refreshKnapsack();
    } else {
        knapsackRequest?.abort();
    }
}

function showCountConflict(count) {
    showMessage("no-match", `${count} dishes locked.`, `Set Items to ${count} or unlock a dish.`);
}

function showBudgetConflict(minimum) {
    showMessage("no-match", `Locked dishes cost ${rupees(minimum)}.`, "Raise the budget or unlock a dish.");
}

function showDraft() {
    if (locked.size === 0) {
        showMessage("empty", "Double-click or double-tap to lock a dish.");
        return;
    }

    const count = readCount();
    const budget = readBudget();
    let total = 0;
    for (const id of locked) {
        total += rows.get(id).item.price;
    }
    if (count !== null && locked.size > count) {
        showCountConflict(locked.size);
    } else if (budget !== null && total > budget) {
        showBudgetConflict(total);
    } else {
        const label = count === null ? `${locked.size} locked` : `${locked.size} of ${count} locked`;
        const spent = `${rupees(total)} on tray`;
        const detail = budget === null ? spent : `${spent} · ${rupees(budget - total)} left`;
        showMessage("locked", label, detail);
    }
}

function updateStepper() {
    const count = readCount();
    less.disabled = count === 1;
    more.disabled = count === itemLimit;
}

function resetResult(input) {
    input?.removeAttribute("aria-invalid");
    closeComboPicker();
    if (search) {
        search.abort();
        search = undefined;
        findButton.disabled = false;
        anotherCombo.removeAttribute("aria-disabled");
    }
    currentCombo = undefined;
    showDraft();
    paintPicks();
    refreshKnapsack();
}

function toggleLock(id) {
    if (!locked.delete(id)) {
        locked.add(id);
    }
    resetResult();
}

function adjustCount(amount) {
    const previous = Number(countInput.value);
    const start = Number.isInteger(previous) && previous >= 1 ? previous : 1;
    countInput.value = Math.max(1, Math.min(itemLimit, start + amount));
    resetResult(countInput);
    updateStepper();
}

function invalidInput(input, message) {
    showMessage("error", message);
    input.setAttribute("aria-invalid", "true");
    input.focus();
}

async function findCombo(cursor = 0) {
    if (search) {
        return;
    }

    const budget = readBudget();
    const count = readCount();
    if (budget === null) {
        invalidInput(budgetInput, `Enter a whole-rupee budget from ₹0 to ${rupees(maxBudget)}.`);
        return;
    }
    if (count === null) {
        invalidInput(countInput, `Choose an item count from 1 to ${itemLimit}.`);
        return;
    }

    closeComboPicker();
    const params = comboParams(budget, count);
    if (cursor) {
        params.set("cursor", cursor);
    }

    const controller = new AbortController();
    search = controller;
    findButton.disabled = true;
    anotherCombo.setAttribute("aria-disabled", "true");
    if (!cursor) {
        currentCombo = undefined;
        paintPicks();
        showMessage("loading", "Checking the menu…");
    }

    try {
        await loadMenu();
        const result = await fetchJson(`/api/combo?${params}`, { signal: controller.signal });
        if (controller.signal.aborted) {
            return;
        }
        if (result.found) {
            showCombo(result);
        } else if (result.reason === "locked-count") {
            showCountConflict(result.lockedCount);
        } else if (result.reason === "locked-budget") {
            showBudgetConflict(result.minimum);
        } else {
            const subject = count === 1 ? "1 item starts" : `${count} items start`;
            const title = locked.size ? `This tray needs at least ${rupees(result.minimum)}.`
                : `${subject} at ${rupees(result.minimum)}.`;
            showMessage("no-match", title,
                "Try a higher budget or fewer items.");
        }
    } catch {
        if (!controller.signal.aborted) {
            if (cursor) {
                showMessage("error", "Couldn’t load another combo. Try again.");
            } else {
                showMessage("error", "Couldn’t reach the canteen.", "Try Find my combo again.");
            }
        }
    } finally {
        if (search === controller) {
            search = undefined;
            findButton.disabled = false;
            anotherCombo.removeAttribute("aria-disabled");
        }
    }
}

budgetInput.addEventListener("input", () => resetResult(budgetInput));
countInput.addEventListener("input", () => {
    resetResult(countInput);
    updateStepper();
});
less.addEventListener("click", () => adjustCount(-1));
more.addEventListener("click", () => adjustCount(1));
marketToggle.addEventListener("click", toggleKnapsack);
form.addEventListener("submit", (event) => {
    event.preventDefault();
    findCombo();
});
clearLocks.addEventListener("click", () => {
    locked.clear();
    resetResult();
    findButton.focus({ preventScroll: true });
});
ticket.addEventListener("pointerdown", () => {
    suppressTrayClick = false;
}, true);
ticket.addEventListener("click", (event) => {
    if (suppressTrayClick && event.detail > 0) {
        suppressTrayClick = false;
        event.preventDefault();
        event.stopPropagation();
    }
}, true);
anotherCombo.addEventListener("pointerdown", (event) => {
    if (!event.isPrimary || event.button !== 0 || search || placeButton.disabled || !(currentCombo?.matches > 1)) {
        return;
    }
    anotherCombo.setPointerCapture(event.pointerId);
    comboHold = {
        id: event.pointerId,
        x: event.clientX,
        y: event.clientY,
        timer: window.setTimeout(() => {
            suppressTrayClick = true;
            stopComboHold();
            openComboPicker();
        }, comboHoldTime)
    };
    anotherCombo.classList.add("is-holding");
});
anotherCombo.addEventListener("pointermove", (event) => {
    if (comboHold?.id === event.pointerId && Math.hypot(event.clientX - comboHold.x, event.clientY - comboHold.y) > 9) {
        suppressTrayClick = true;
        stopComboHold();
    }
});
for (const event of ["pointerup", "pointercancel", "lostpointercapture"]) {
    anotherCombo.addEventListener(event, (pointer) => {
        if (comboHold?.id === pointer.pointerId) {
            stopComboHold();
        }
    });
}
window.addEventListener("blur", stopComboHold);
anotherCombo.addEventListener("contextmenu", (event) => event.preventDefault());
anotherCombo.addEventListener("click", () => {
    if (currentCombo?.more) {
        findCombo(currentCombo.cursor);
    } else {
        openComboPicker();
    }
});
anotherCombo.addEventListener("keydown", (event) => {
    if (event.key === "ArrowDown") {
        event.preventDefault();
        openComboPicker();
    }
});
ticket.addEventListener("keydown", (event) => {
    if (event.key === "Escape" && picker) {
        event.preventDefault();
        closeComboPicker(true);
    }
});
comboPickerBack.addEventListener("click", () => closeComboPicker(true));
comboLoadMore.addEventListener("click", loadComboPage);
comboPickerScroll.addEventListener("scroll", () => {
    const { scrollHeight, scrollTop, clientHeight } = comboPickerScroll;
    if (picker && !picker.failed && scrollHeight - scrollTop - clientHeight < 64) {
        loadComboPage();
    }
}, { passive: true });
updateStepper();
setupOrders({
    node, rupees, fetchJson, loadMenu, placeButton,
    getTray: () => currentCombo,
    getDish: (id) => rows.get(id)?.item,
    onPlaceError: (message) => showMessage("error", message)
});
loadMenu().catch(() => {
    menuGrid.replaceChildren(node("p", "menu-message", "The menu couldn’t load. Try Find my combo to reconnect."));
});

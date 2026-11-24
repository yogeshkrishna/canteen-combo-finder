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
const menuGrid = document.querySelector("#menu-grid");
const menuTabs = document.querySelector("#menu-tabs");
const ticket = document.querySelector("#ticket");
const receipt = document.querySelector("#receipt");

const formatter = new Intl.NumberFormat("en-IN");
const rupees = (amount) => `₹${formatter.format(amount)}`;
const rows = new Map();
let menu;
let itemLimit = Number(countInput.max);
let maxBudget = 999999;
let currentStall = stalls[0].id;
let search;
let menuRequest;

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
            row.append(icon, name, picked, price);
            list.append(row);
            rows.set(item.id, { row, item, picked });
        }
        card.append(heading, list);
        menuGrid.append(card);
    }
    switchStall(currentStall);
}

async function fetchJson(path, signal) {
    const response = await fetch(path, { signal });
    if (!response.ok) {
        throw new Error(`Request failed with status ${response.status}`);
    }
    return response.json();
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
            document.querySelector("#menu-count").textContent = `${itemLimit} items`;
            updateStepper();
        }).finally(() => {
            menuRequest = undefined;
        });
    }
    await menuRequest;
}

function paintPicks(ids = []) {
    const selected = new Set(ids);
    const selectedStalls = new Set();
    for (const [id, { row, item, picked }] of rows) {
        const isPicked = selected.has(id);
        row.classList.toggle("is-picked", isPicked);
        picked.hidden = !isPicked;
        if (isPicked) {
            selectedStalls.add(item.category);
        }
    }
    for (const tab of menuTabs.children) {
        tab.classList.toggle("has-picks", selectedStalls.has(tab.dataset.stall));
    }

    if (ids.length && !selectedStalls.has(currentStall)) {
        switchStall(rows.get(ids[0]).item.category);
    }
}

function showMessage(state, title, detail) {
    ticket.dataset.state = state;
    receipt.replaceChildren(node("p", "receipt-message", title));
    if (detail) {
        receipt.append(node("p", "receipt-detail", detail));
    }
}

function showCombo(result, count) {
    ticket.dataset.state = "found";
    const figures = node("div", "receipt-figures");
    figures.setAttribute("aria-hidden", "true");
    const total = node("span", "receipt-total", rupees(result.total));
    const left = node("span", "receipt-left", `${rupees(result.left)} left`);
    const spent = node("span", "receipt-spent");
    spent.append(total, node("span", "receipt-caption", "total"));
    figures.append(spent, left);
    const summary = node("span", "sr-only", rupees(result.total) + " total. " + rupees(result.left) + " left.");
    receipt.replaceChildren(summary, figures);

    if (count <= 3) {
        const picks = node("ul", "receipt-picks");
        for (const id of result.ids) {
            const item = rows.get(id).item;
            const pick = node("li", "receipt-pick");
            pick.append(node("span", "receipt-dish", item.name),
                node("span", "receipt-price", rupees(item.price)));
            picks.append(pick);
        }
        receipt.append(picks);
    } else {
        receipt.append(node("p", "receipt-detail", `${count} items marked on the menu.`));
    }
    paintPicks(result.ids);
}

function updateStepper() {
    const count = Number(countInput.value);
    const validCount = Number.isInteger(count) && count >= 1 && count <= itemLimit;
    less.disabled = validCount && count === 1;
    more.disabled = validCount && count === itemLimit;
}

function resetResult(input) {
    input.removeAttribute("aria-invalid");
    if (search) {
        search.abort();
        search = undefined;
        findButton.disabled = false;
    }
    if (ticket.dataset.state !== "empty") {
        paintPicks();
        showMessage("empty", "Your picks will show up here.");
    }
}

function adjustCount(amount) {
    const previous = Number(countInput.value);
    const start = Number.isInteger(previous) && previous >= 1 ? previous : 1;
    countInput.value = Math.max(1, Math.min(itemLimit, start + amount));
    resetResult(countInput);
    updateStepper();
}

function invalidInput(input, message) {
    paintPicks();
    showMessage("error", message);
    input.setAttribute("aria-invalid", "true");
    input.focus();
}

async function submitCombo(event) {
    event.preventDefault();
    if (search) {
        return;
    }

    const budget = Number(budgetInput.value);
    const count = Number(countInput.value);
    if (!/^\d{1,6}$/.test(budgetInput.value) || budget > maxBudget) {
        invalidInput(budgetInput, `Enter a whole-rupee budget from ₹0 to ${rupees(maxBudget)}.`);
        return;
    }
    if (!/^\d{1,2}$/.test(countInput.value) || count < 1 || count > itemLimit) {
        invalidInput(countInput, `Choose an item count from 1 to ${itemLimit}.`);
        return;
    }

    const controller = new AbortController();
    search = controller;
    findButton.disabled = true;
    paintPicks();
    showMessage("loading", "Checking the menu…");

    try {
        await loadMenu();
        const result = await fetchJson(`/api/combo?budget=${budget}&count=${count}`, controller.signal);
        if (controller.signal.aborted) {
            return;
        }
        if (result.found) {
            showCombo(result, count);
        } else {
            const subject = count === 1 ? "1 item starts" : `${count} items start`;
            showMessage("no-match", `${subject} at ${rupees(result.minimum)}.`,
                "Try a higher budget or fewer items.");
        }
    } catch {
        if (!controller.signal.aborted) {
            showMessage("error", "Couldn’t reach the canteen.", "Try Find my combo again.");
        }
    } finally {
        if (search === controller) {
            search = undefined;
            findButton.disabled = false;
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
form.addEventListener("submit", submitCombo);
updateStepper();
loadMenu().catch(() => {
    menuGrid.replaceChildren(node("p", "menu-message", "The menu couldn’t load. Try Find my combo to reconnect."));
});

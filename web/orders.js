const customerKey = "canteen.customer";
const emptyBoard = { queued: [], ready: [], collected: [] };

function storedCustomer() {
    try {
        const value = localStorage.getItem(customerKey);
        return /^[a-f0-9]{32}$/.test(value ?? "") ? value : null;
    } catch {
        return null;
    }
}

function randomKey() {
    return Array.from(crypto.getRandomValues(new Uint8Array(16)),
        (byte) => byte.toString(16).padStart(2, "0")).join("");
}

function tokenLabel(token) {
    return `#${String(token).padStart(3, "0")}`;
}

export function setupOrders({ node, rupees, fetchJson, loadMenu, placeButton, getTray, getDish, onPlaceError }) {
    const views = [...document.querySelectorAll(".counter-nav [data-view]")];
    const lanes = [...document.querySelectorAll(".kitchen-nav [data-lane]")];
    const collectCount = document.querySelector("#collect-count");
    const collectSummary = document.querySelector("#collect-ready-summary");
    const collectList = document.querySelector("#collect-list");
    const collectEmpty = document.querySelector("#collect-empty");
    const collectStatus = document.querySelector("#collect-status");
    const kitchenSurface = document.querySelector("#kitchen-tickets");
    const kitchenTitle = document.querySelector("#kitchen-lane-title");
    const kitchenSummary = document.querySelector("#kitchen-summary");
    const kitchenList = document.querySelector("#kitchen-list");
    const kitchenEmpty = document.querySelector("#kitchen-empty");
    const kitchenStatus = document.querySelector("#kitchen-status");
    const queueCount = document.querySelector("#queue-count");
    const readyCount = document.querySelector("#ready-count");

    let view = "order";
    let lane = "queued";
    let customer = storedCustomer();
    let kitchenBoard;
    let kitchenKey;
    let collectKey;
    let request;
    let busy = false;
    let pendingPlacement;

    function notice(element, text, tone = "success") {
        element.textContent = text;
        element.hidden = text === "";
        element.dataset.tone = tone;
    }

    function getCustomer() {
        customer = storedCustomer() ?? customer;
        if (!customer) {
            customer = randomKey();
            try {
                localStorage.setItem(customerKey, customer);
            } catch {
                // The current tab can still track its orders if browser storage is unavailable.
            }
        }
        return customer;
    }

    function post(path, params) {
        return fetchJson(`${path}?${params}`, {
            method: "POST",
            headers: { "X-Canteen-Order": "1" }
        });
    }

    function orderAction(label, action, order, primary = false) {
        const button = node("button", primary ? "order-action order-action-primary" : "order-action", label);
        button.type = "button";
        button.setAttribute("aria-label", `${label}, token ${tokenLabel(order.token)}`);
        button.addEventListener("click", () => changeOrder(order, action, button));
        return button;
    }

    function ticket(order, stage, kitchen) {
        const card = node("li", "order-ticket");
        card.dataset.stage = stage;
        card.dataset.token = order.token;
        const title = node("div", "order-ticket-title");
        const token = node("h3", "order-token", tokenLabel(order.token));
        token.setAttribute("aria-label", `Order token ${tokenLabel(order.token)}`);
        let state = stage === "ready" ? "Ready" : "Collected";
        if (stage === "queued") {
            state = order.position === 1 ? "Next up" : `Position ${order.position}`;
        }
        title.append(token, node("span", "order-stage", state));

        const dishes = node("ul", "order-dishes");
        dishes.setAttribute("aria-label", "Dishes");
        for (const id of order.items) {
            const dish = getDish(id);
            const entry = node("li", "order-dish");
            if (dish) {
                const icon = node("span", "order-dish-icon", dish.icon);
                icon.setAttribute("aria-hidden", "true");
                entry.append(icon);
            }
            entry.append(node("span", "order-dish-name", dish?.name ?? `Menu item ${id + 1}`));
            dishes.append(entry);
        }

        const footer = node("div", "order-ticket-footer");
        const count = `${order.items.length} ${order.items.length === 1 ? "dish" : "dishes"}`;
        footer.append(node("span", "order-size", count), node("strong", "order-total", rupees(order.total)));
        card.append(title, dishes, footer);

        const actions = node("div", "order-ticket-actions");
        if (kitchen && stage === "queued") {
            actions.append(orderAction("Mark cooked", order.position === 1 ? "cook-next" : "cook", order, true));
            if (order.position > 1) {
                actions.append(orderAction("Put first", "first", order));
            }
        } else if (kitchen && stage === "ready") {
            actions.append(orderAction("Back to queue", "return", order));
        } else if (stage === "ready") {
            actions.append(orderAction("Collect order", "collect", order, true));
        }
        if (actions.childElementCount) {
            card.append(actions);
        }
        return card;
    }

    function paintKitchen(board) {
        queueCount.textContent = board.queued.length;
        readyCount.textContent = board.ready.length;
        const orders = board[lane];
        const key = JSON.stringify([lane, orders]);
        if (key === kitchenKey) {
            return;
        }
        kitchenKey = key;
        const awaiting = lane === "queued";
        kitchenSummary.textContent = awaiting ? `${orders.length} waiting` : `${orders.length} ready`;
        kitchenList.replaceChildren(...orders.map((order) => ticket(order, lane, true)));
        kitchenEmpty.textContent = awaiting ? "New orders will join the queue here." : "Cooked orders will show here.";
        kitchenEmpty.hidden = orders.length > 0;
    }

    function paintCollect(board) {
        const ready = board.ready.length;
        collectCount.textContent = ready > 99 ? "99+" : ready;
        collectCount.hidden = ready === 0;
        if (view !== "collect") {
            return;
        }
        const key = JSON.stringify(board);
        if (key === collectKey) {
            return;
        }
        collectKey = key;
        collectSummary.textContent = `${ready} ready`;
        const tickets = [
            ...board.ready.map((order) => ticket(order, "ready", false)),
            ...board.queued.map((order) => ticket(order, "queued", false)),
            ...board.collected.map((order) => ticket(order, "collected", false))
        ];
        collectList.replaceChildren(...tickets);
        collectEmpty.hidden = tickets.length > 0;
    }

    async function refreshOrders(force = false) {
        if (request && !force) {
            return;
        }
        request?.abort();
        request = undefined;
        const kitchen = view === "kitchen";
        customer = storedCustomer() ?? customer;
        if (!kitchen && !customer) {
            paintCollect(emptyBoard);
            return;
        }

        const controller = new AbortController();
        request = controller;
        const path = kitchen ? "/api/orders" : `/api/orders?customer=${customer}`;
        const status = kitchen ? kitchenStatus : collectStatus;
        try {
            const [board] = await Promise.all([
                fetchJson(path, { signal: controller.signal }),
                view === "order" ? null : loadMenu()
            ]);
            if (controller.signal.aborted) {
                return;
            }
            if (status.dataset.tone === "connection") {
                notice(status, "");
            }
            if (kitchen) {
                kitchenBoard = board;
                paintKitchen(board);
            } else {
                paintCollect(board);
            }
            return board;
        } catch {
            if (!controller.signal.aborted && view !== "order") {
                notice(status, "Couldn’t load tickets. Waiting to reconnect.", "connection");
            }
        } finally {
            if (request === controller) {
                request = undefined;
            }
        }
    }

    function showView(next, updateAddress = true) {
        view = next;
        for (const button of views) {
            const active = button.dataset.view === next;
            button.setAttribute("aria-pressed", String(active));
            document.getElementById(button.getAttribute("aria-controls")).hidden = !active;
        }
        if (updateAddress) {
            const address = new URL(location.href);
            address.hash = next === "order" ? "" : next;
            history.replaceState(null, "", address);
        }
        if (view === "kitchen") {
            collectCount.hidden = true;
        }
        refreshOrders(true);
    }

    function showLane(next, refresh = true) {
        lane = next;
        for (const button of lanes) {
            button.setAttribute("aria-pressed", String(button.dataset.lane === next));
        }
        kitchenSurface.dataset.lane = next;
        kitchenTitle.textContent = next === "queued" ? "To cook" : "Ready for pickup";
        if (kitchenBoard) {
            paintKitchen(kitchenBoard);
        }
        if (refresh) {
            refreshOrders(true);
        }
    }

    function showReturnedOrder(token) {
        showLane("queued", false);
        kitchenList.querySelector(`[data-token="${token}"]`)?.scrollIntoView({ block: "nearest", inline: "nearest" });
    }

    async function placeOrder() {
        const tray = getTray();
        if (!tray || busy) {
            return;
        }
        const owner = getCustomer();
        const items = tray.ids.join(",");
        if (pendingPlacement?.items !== items || pendingPlacement.customer !== owner) {
            pendingPlacement = { items, customer: owner, request: randomKey() };
        }
        busy = true;
        placeButton.disabled = true;
        placeButton.textContent = "Placing…";
        try {
            const order = await post("/api/orders", new URLSearchParams(pendingPlacement));
            pendingPlacement = undefined;
            const sameTray = getTray() === tray;
            if (sameTray) {
                placeButton.hidden = true;
            }
            notice(collectStatus, `Token ${tokenLabel(order.token)} placed.`);
            if (view === "order" && sameTray) {
                showView("collect");
            } else {
                refreshOrders(true);
            }
        } catch (error) {
            if (getTray() === tray) {
                onPlaceError(error instanceof TypeError ? "Couldn’t place your order. Try again." : error.message);
            }
        } finally {
            busy = false;
            placeButton.disabled = false;
            placeButton.textContent = "Place order";
        }
    }

    async function changeOrder(order, action, button) {
        if (busy) {
            return;
        }
        const collecting = action === "collect";
        const status = collecting ? collectStatus : kitchenStatus;
        const params = new URLSearchParams({ token: order.token, version: order.version });
        if (collecting) {
            params.set("customer", getCustomer());
        }
        busy = true;
        button.disabled = true;
        notice(status, "");
        const token = tokenLabel(order.token);
        const messages = {
            "cook-next": `Token ${token} is ready.`,
            cook: `Token ${token} is ready.`,
            first: `Token ${token} is first in the queue.`,
            return: `Token ${token} returned to the queue.`,
            collect: `Token ${token} collected.`
        };
        let needsRefresh = true;
        try {
            const result = await post(`/api/orders/${action}`, params);
            notice(status, messages[action]);
            if (result.board) {
                kitchenBoard = result.board;
                needsRefresh = false;
                if (view === "kitchen") {
                    request?.abort();
                    request = undefined;
                    if (action === "return") {
                        showReturnedOrder(order.token);
                    } else {
                        paintKitchen(kitchenBoard);
                    }
                }
            }
        } catch (error) {
            notice(status, error instanceof TypeError ? "Couldn’t update the ticket. Try again." : error.message, "error");
        } finally {
            if (needsRefresh) {
                const board = await refreshOrders(true);
                if (action === "return" && view === "kitchen" && board?.queued.some(
                    (ticket) => ticket.token === order.token && ticket.version === order.version + 1
                )) {
                    notice(status, messages.return);
                    showReturnedOrder(order.token);
                }
            }
            button.disabled = false;
            busy = false;
        }
    }

    function viewFromAddress() {
        const next = location.hash.slice(1);
        return views.some((button) => button.dataset.view === next) ? next : "order";
    }

    for (const button of views) {
        button.addEventListener("click", () => showView(button.dataset.view));
    }
    for (const button of lanes) {
        button.addEventListener("click", () => showLane(button.dataset.lane));
    }
    placeButton.addEventListener("click", placeOrder);
    window.addEventListener("hashchange", () => showView(viewFromAddress(), false));
    window.addEventListener("storage", (event) => {
        if (event.key === customerKey) {
            customer = storedCustomer();
            refreshOrders(true);
        }
    });
    document.addEventListener("visibilitychange", () => {
        if (!document.hidden) {
            refreshOrders(true);
        }
    });
    window.setInterval(() => {
        if (!document.hidden && !busy) {
            refreshOrders();
        }
    }, 2000);
    showView(viewFromAddress(), false);
}

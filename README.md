<p align="center">
  <img src="web/assets/stall.webp" width="100" alt="">
</p>

<h1 align="center">Canteen Combo Finder</h1>

<p align="center"><strong>Semester 3 · Data Structures and Applications</strong></p>

<p align="center">
  <a href="https://canteen-combo-finder-dsa.vercel.app/">Hosted demo</a> ·
  <a href="#try-it">Try it</a> ·
  <a href="#the-combo-solver">C implementation</a> ·
  <a href="#run-locally">Run locally</a>
</p>

I built this for my third-semester Data Structures and Applications course. I wanted to use the arrays, heaps, and linked lists I was studying in a project I could demo end to end. The result is a campus canteen app that finds a tray for your exact dish count and budget, then gives you a token to follow it through the kitchen. I learned exact-count knapsack while building the solver.

The EL submission includes the [project poster (PDF)](docs/canteen-combo-finder-poster.pdf) and [report (DOCX)](docs/canteen-combo-finder-el-report.docx).

![The canteen menu and a ₹150 tray with Samosa locked, Poha selected, and Veg Fried Rice selected](docs/screenshots/tray-builder.png)

## Try it

1. Set **₹150** and **3 items**. Double-click or double-tap **Samosa** to lock it. **Find my combo** adds **Poha** and **Veg Fried Rice** for a total of **₹150**. Press <kbd>Space</kbd> on a dish to lock it with the keyboard.
2. Click **Another combo** to cycle through tied best trays. Hold it for a second or press <kbd>↓</kbd> while it’s focused to browse every affordable tray. The list loads as you scroll. Pick a row to use that tray. If the other trays are cheaper, a regular click opens the list.
3. Click **20 items** to inspect the solver’s table. The gold cell shows **4 ways** to fill the two open slots for ₹130 after locking the ₹20 samosa.

<table>
  <thead>
    <tr>
      <th align="left">Combo picker</th>
      <th align="left">Knapsack table</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td width="38%" valign="top"><a href="docs/screenshots/combo-picker.png"><img src="docs/screenshots/combo-picker.png" alt="Tray picker showing 156 affordable matches, highest totals first"></a></td>
      <td width="62%" valign="top"><a href="docs/screenshots/knapsack-table.png"><img src="docs/screenshots/knapsack-table.png" alt="The two-dish row has four ways to reach ₹130 after locking the samosa"></a></td>
    </tr>
  </tbody>
</table>

## The combo solver

The menu is an **array of 20 C structs**. Each entry holds a dish name, category, icon, and price. Locks and tray picks use a **bitmask** with one bit per dish. The solver sets a bit when adding a dish and checks it when reading the tray. [Menu and bitmask](src/canteen.c#L5-L31)

### The min-heap checks affordability

The solver subtracts the locked dishes from the budget and dish count. It puts the unlocked prices into an array, then uses `heapify()` to build a **binary min-heap** from the bottom up. `sift_down()` compares a parent with its cheaper child to restore heap order. Each `pop_min()` takes the cheapest price, moves the last entry to the root, and sifts it down.

```c
static int pop_min(int heap[], int *size) {
    int price = heap[0];
    --*size;
    heap[0] = heap[*size];
    sift_down(heap, *size, 0);
    return price;
}
```

The solver pops one price per open slot. With a ₹50 budget, three dishes, and a locked samosa, those prices are **₹15 and ₹25**. Adding the samosa gives a **₹60 minimum**, so the search can report the shortfall early. Building and drawing from the heap takes `O(n + k log n)` for `n` unlocked dishes and `k` open slots. [Heap functions](src/canteen.c#L119-L159)

### Exact-count knapsack finds the best tray

This was what I learned beyond class for the project. A **0/1 knapsack** lets each dish appear once. I added the exact dish count as a dimension, so the table counts how many ways to reach each subtotal with exactly that many dishes.

```c
const uint32_t *skip = ways_row(table, start + 1, count);
const uint32_t *take = ways_row(table, start + 1, count - 1);
for (int sum = 0; sum < table->columns; ++sum) {
    current[sum] = skip[sum] + (sum >= price ? take[sum - price] : 0);
}
```

C finds the highest reachable subtotal in the target-count row and uses the counts to recover the dish IDs. Those same counts let **Another combo** step through ties and let the picker jump to later rows in batches. The table advances in ₹5 steps on this menu because all the prices are multiples of ₹5. [Fill the table](src/canteen.c#L53-L68) · [Recover a tray](src/canteen.c#L101-L117) · [Page through matches](src/canteen.c#L161-L179)

## The kitchen queue

**Place order** sends the selected tray to **Kitchen → Queue** and issues a token. **Mark cooked** moves it to **Ready**. In the browser profile that placed the order, open **Collect** and choose **Collect order** once the token is ready.

<table>
  <thead>
    <tr>
      <th align="left">Kitchen queue</th>
      <th align="left">Ready for pickup</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td width="61%" valign="top"><a href="docs/screenshots/kitchen-queue.png"><img src="docs/screenshots/kitchen-queue.png" alt="Two numbered kitchen tickets with Mark cooked and Put first controls"></a></td>
      <td width="39%" valign="top"><a href="docs/screenshots/ready-for-pickup.png"><img src="docs/screenshots/ready-for-pickup.png" alt="Token #001 is Ready and can be collected from the customer view"></a></td>
    </tr>
  </tbody>
</table>

**Queue** and **Ready** are **doubly linked lists**. Each ticket has `previous` and `next` pointers. The lists keep a `head` and a `tail`, which makes both ends easy to update. [Order structs](src/orders.h#L34-L56)

| Action | What the pointers do |
| --- | --- |
| **Place order** | `append()` adds the new ticket to the tail of Queue. |
| **Mark cooked** | `unlink_order()` detaches the ticket, then `append()` adds it to Ready. |
| **Put first** | Detach the ticket and `prepend()` it at the head of Queue. |
| **Back to queue** | Detach the ticket from Ready and append it to the tail of Queue. |
| **Collect order** | Detach the ticket from Ready and record it as Collected. |

```c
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
```

`find_order()` walks the list in `O(n)` to find a token. Once it has the node, removing or reinserting it takes `O(1)` pointer updates. SQLite saves ticket numbers, states, and positions so C can rebuild the lists after a restart. State changes are transactional, and a ticket version lets C reject an action from an out-of-date screen. [List operations](src/orders.c#L38-L85) · [Move and save an order](src/orders.c#L307-L377)

## Run locally

On **Windows**, clone the repo, install GCC, and run the PowerShell script from the project directory.

```powershell
./run.ps1
```

Open [localhost:8765](http://127.0.0.1:8765/). The C17 server serves the HTML, CSS, JavaScript, and JSON API. Local orders are saved to `canteen-orders.sqlite3`. Set `CANTEEN_ORDERS_DB` to use a different database file. To demo both sides, open **Order** and **Kitchen** in separate tabs.

<details>
<summary>Linux or macOS</summary>

Install a C compiler and the SQLite development library. Build and run from the project directory.

```sh
cc -std=c17 -O2 -Wall -Wextra -Wpedantic src/server.c src/canteen.c src/orders.c -lsqlite3 -o canteen
./canteen
```

</details>

<details>
<summary>Docker and Vercel</summary>

Build with `docker build -t canteen-combo-finder .`. Mount a named volume to retain tickets when the container is replaced.

```sh
docker run --rm -p 127.0.0.1:8765:8765 \
  --env CANTEEN_ORDERS_DB=/var/lib/canteen/orders.sqlite3 \
  --mount type=volume,source=canteen-orders,target=/var/lib/canteen canteen-combo-finder
```

To deploy to Vercel, import the repository using the **Container** preset and set `PORT=8765`. The hosted demo uses temporary SQLite storage, so tickets can reset. Use the local app or a Docker volume for a persistent queue.

</details>

<sub>Stall artwork is bundled in <a href="web/assets/stall.webp">the app assets</a>. Bricolage Grotesque is distributed under the <a href="web/assets/bricolage-LICENSE.txt">SIL Open Font License</a>.</sub>

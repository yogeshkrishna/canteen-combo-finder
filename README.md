# Canteen Combo Finder

A single-screen campus canteen with a fixed menu of 20 dishes. Enter a whole-rupee budget and an item count from 1 to 20. The app picks that many different dishes with the highest total within the budget.

Double-click or double-tap a dish to reserve it on your tray. You can also focus a dish with the keyboard and press Space. While you edit your inputs, the tray shows your locked dishes and remaining budget. Choose **Find my combo** to fill the remaining slots. Use **Another combo** to cycle through equally priced matches. Select a dish's visible lock to release it, or choose **Clear locks** when two or more dishes are locked.

Select **20 items** above the menu to see the C solver's knapsack table. Rows are exact dish counts, columns are subtotals, and each cell shows how many combinations reach that subtotal. The gold cell marks the best fit. When dishes are locked, the table shows the slots and budget that remain. Select **Back to menu** to return.

## Place, cook, and collect

1. In **Order**, find a combo and choose **Place order**. The tray gets a numbered token and joins the kitchen queue.
2. In **Kitchen → Queue**, choose **Mark cooked** to move a ticket to **Ready**. Use **Put first** to bring a waiting ticket to the front, or **Back to queue** in **Ready** to return a ticket to the end of the queue.
3. In **Collect**, watch your token move from its queue position to **Ready**, then choose **Collect order**. Open this view in the browser profile that placed the order.

## Run on Windows

With GCC available on your PATH, open PowerShell in this folder and run:

```powershell
./run.ps1
```

Open [the local canteen](http://127.0.0.1:8765/) in your browser. Use `Ctrl+C` in PowerShell to stop the server. The script also accepts `-Port 8766` if you want a different port.

On Linux or macOS, install the SQLite development headers and library, then build and start the server from this folder.

```sh
cc -std=c17 -O2 -Wall -Wextra -Wpedantic src/server.c src/canteen.c src/orders.c -lsqlite3 -o canteen
./canteen
```

The server saves tickets in `canteen-orders.sqlite3` in this folder. Set `CANTEEN_ORDERS_DB` to use a different database file. Keep the same file when restarting to retain ticket numbers, order status, and queue positions.

## Deploy on Vercel

The [live demo](https://canteen-combo-finder-dsa.vercel.app/) uses a temporary SQLite file for orders. Use the local run or the Docker volume below to keep orders across restarts.

1. In Vercel, create a project and import the `canteen-combo-finder` GitHub repository. Grant Vercel access to the repository if prompted.
2. Use the repository root and the **Container** preset. Vercel detects the root `Dockerfile`, which builds the Linux C server and bundles the frontend.
3. Set the `PORT` environment variable to `8765` and choose **Deploy**.
4. Open the deployment URL, lock the samosa, and try **₹150 for 3 items**. The result should include the samosa and show ₹150 total.

The same server serves the page and the API from the container. To run locally in Docker, build with `docker build -t canteen-combo-finder .` and start it as follows. The named volume keeps orders across container restarts and replacements.

```sh
docker run --rm -p 127.0.0.1:8765:8765 \
  --env CANTEEN_ORDERS_DB=/var/lib/canteen/orders.sqlite3 \
  --mount type=volume,source=canteen-orders,target=/var/lib/canteen canteen-combo-finder
```

## How it works

1. `src/canteen.c` stores the menu in an array of C structs and solves the tray with exact-count 0/1 knapsack.
2. `src/server.c` serves the page and returns the menu, combo and knapsack table as JSON. It listens on localhost by default. The container sets `CANTEEN_BIND_ALL=1` and uses `PORT` for the listener.
3. `web/app.js` sends the budget, item count and locked dish IDs to C. It displays the selected tray and fetches the solver's table when the table view is open.
4. `src/orders.c` builds the waiting and ready queues as doubly linked lists. Each ticket node links to the tickets before and after it. New orders append at the tail, and cooking moves a ticket from the waiting list to the ready list. Once a node is found, detaching and moving it take constant time. Looking up a token and rebuilding the lists from SQLite take a pass through the active tickets.
5. SQLite saves each queue change in a transaction. The server checks the ticket's version before moving it so a click from an older view cannot repeat an action that already happened.

The solver subtracts the locked dishes from the budget and item count. A dynamic programming cell counts the ways to pick an exact number of dishes at an exact subtotal from the remaining menu. For each menu item, C adds the ways that skip it to the ways that take it. Both choices advance to the next dish, so a dish can only be used once.

C finds the largest reachable subtotal in the requested-count row and uses the table to recover the dish IDs. **Another combo** uses the counts to skip to the next equally priced tray in menu order. If no tray fits, C adds the cheapest available dishes to the locked subtotal to report the minimum budget.

The table caps the subtotals at the available menu total. Its columns advance by the greatest common divisor of the available prices, so when every price is divisible by ₹5, it uses ₹5 steps.

| Budget | Items | Result |
| --- | --- | --- |
| ₹150 | 3 | Samosa, Poha, and Veg Fried Rice for ₹150 |
| ₹126 | 3 | ₹125 total with ₹1 left |
| ₹50 | 3 | The least expensive three dishes cost ₹60 |

## Artwork

The stall illustration was made with the built-in image generation tool and exported to [`web/assets/stall.webp`](web/assets/stall.webp).

<details>
<summary>Image prompt</summary>

Create a single clean cutout illustration for the yellow hero card of a playful indie campus canteen web app. A tiny Indian college snack kiosk seen at a slight three-quarter angle, with a scalloped strawberry-red and cream striped awning, a golden yellow counter, and dark maroon outlines. A friendly triangular samosa character with very simple dot eyes peeks over the counter with a little glass of chai and a lime drink beside it. Compact square composition, centered and fully visible, occupying most of the frame. Bright warm indie zine and food-sticker illustration, playful rounded silhouette, flat block colors with restrained risograph texture, a strong readable outline, a couple of small cream sparkles hugging the stall. Palette: cherry red, warm ivory, turmeric gold, a little mint and soft pink, espresso ink. Cheerful market-stall identity with clean forms readable at 190px wide. Isolated on a genuinely transparent background, no background shape, no frame, no lettering or typography or numbers anywhere, no watermark. One finished image, not a mockup.

</details>

Bricolage Grotesque is included under the SIL Open Font License. The license is in `web/assets/bricolage-LICENSE.txt`.

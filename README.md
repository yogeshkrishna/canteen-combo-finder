# Canteen Combo Finder

A single-screen campus canteen with a fixed menu of 20 dishes. Enter a whole-rupee budget and an item count from 1 to 20. The app picks that many different dishes with the highest total within the budget.

Double-click or double-tap a dish to reserve it on your tray. You can also focus a dish with the keyboard and press Space. While you edit your inputs, the tray shows your locked dishes and remaining budget. Choose **Find my combo** to fill the remaining slots. Use **Another combo** to cycle through equally priced matches. Select a dish's visible lock to release it, or choose **Clear locks** when two or more dishes are locked.

## Run on Windows

With GCC available on your PATH, open PowerShell in this folder and run:

```powershell
./run.ps1
```

Open [the local canteen](http://127.0.0.1:8765/) in your browser. Use `Ctrl+C` in PowerShell to stop the server. The script also accepts `-Port 8766` if you want a different port.

On Linux or macOS, build and start the server from this folder:

```sh
cc -std=c17 -O2 -Wall -Wextra -Wpedantic src/server.c src/canteen.c -o canteen
./canteen
```

## Deploy on Vercel

1. In Vercel, create a project and import the `canteen-combo-finder` GitHub repository. Grant Vercel access to the repository if prompted.
2. Use the repository root and the **Container** preset. Vercel detects the root `Dockerfile`, which builds the Linux C server and bundles the frontend.
3. Set the `PORT` environment variable to `8765` and choose **Deploy**.
4. Open the deployment URL, lock the samosa, and try **₹150 for 3 items**. The result should include the samosa and show ₹150 total.

The same server serves the page and both API routes from the container. For a local container check, run `docker build -t canteen-combo-finder .` and `docker run --rm -p 127.0.0.1:8765:8765 canteen-combo-finder` from the repository root.

## How it works

1. `src/canteen.c` keeps the menu in an array of C structs and finds a combo through backtracking.
2. `src/server.c` serves the HTML, CSS, and JavaScript and returns the menu and combo as JSON. It listens on localhost by default. The container sets `CANTEEN_BIND_ALL=1` to receive traffic from the host and uses `PORT` to set the listener.
3. `web/app.js` sends the budget, item count, and locked dish IDs to C. It displays the results and remembers the locks while you use the app. The menu is displayed in four sections on desktop and switches sections on smaller displays.

The search starts with the locked dishes and tries combinations of the remaining menu items in menu order. It drops a branch once its total exceeds the budget. A 20-bit mask records the items in each combo, and the recursion stack holds at most 20 entries.

The API returns the first highest-priced match and whether another match shares its price. **Another combo** sends the mask of the previous match so C can find the next one in order. If there is no affordable match, C adds the cheapest remaining items to the locked subtotal to calculate the minimum budget.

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

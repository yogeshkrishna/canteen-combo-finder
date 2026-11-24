# Canteen Combo Finder

A single-screen campus canteen with a fixed menu of 20 dishes. Enter a whole-rupee budget and an item count from 1 to 20. The app picks that many different dishes with the highest total within the budget.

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

## How it works

1. `src/canteen.c` keeps the menu in an array of C structs and finds a combo through backtracking.
2. `src/server.c` serves the HTML, CSS, and JavaScript and returns the menu and combo as JSON over localhost.
3. `web/app.js` submits the two inputs and displays the total, remaining budget, and selected dishes. The menu is displayed in four sections on desktop and switches sections on smaller displays.

The search tracks the chosen IDs, the running total, and the number of dishes still needed. It only goes forward through the menu, so it visits each combination once. It drops a branch if adding a dish would exceed the budget and stops early on an exact match. There are at most 2²⁰ subsets for the 20-item menu. The stack and the chosen-item array each hold at most 20 entries.

The first combo found at the highest affordable price wins ties. If there is no match, the C backend sorts the prices and sums the cheapest dishes for the requested count.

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

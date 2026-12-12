# Fill Helper

**CSCI 111 Final Project: Ali Alkulaqi**

A C++/Qt desktop app that answers *"how much of this goes in my container, and what does it look like?"*

I started it because I couldn't figure out how many teaspoons of creatine to pour into my large sports bottle. The same problem shows up with recipes and pots, so the app works for any round container: bottles, shakers, cups, jars, pots and pans.

![Main window](docs/main-2d.png)

## What it does

1. **Get the container.** There are three ways:
   - **Take a photo.** The webcam (or a photo file) goes to an AI vision model running locally on the computer. The model identifies the item and estimates its size, and you confirm or pick from its suggestions.
   - **Search your items.** Every saved item is kept in a history list you can search by name.
   - **Type the dimensions.** Enter the inner diameter and height yourself.
2. **Pick an ingredient and an amount** in grams, mL, teaspoons, tablespoons or cups. The ingredient list includes creatine, protein powder, sugar, salt, flour, rice and water, or you can enter your own density.
3. **See the answer:**
   - A kitchen-friendly amount, e.g. **5 g of creatine ≈ 1¼ tsp**.
   - The exact amount in every unit.
   - A diagram showing how high it fills the container, with a warning if it would overflow.
4. **2D or 3D view.** The 3D view can be tilted by dragging the mouse.

| 3D view | Wide pot from above | Overflow warning |
|---|---|---|
| ![](docs/bottle-3d.png) | ![](docs/pot-3d.png) | ![](docs/overflow-3d.png) |

A **console version** (`project.cpp`) runs the same math and saved items in a text menu, with no Qt needed.

## The math

Every container is modeled as a cylinder, measured on the inside.

| Quantity | Formula |
|---|---|
| Volume of the container | V = π · r² · h  (cm³ = mL) |
| Grams → mL | mL = grams ÷ density (g/mL) |
| Fill height | height = mL ÷ (π · r²) |
| Units | 1 tsp = 4.929 mL, 1 tbsp = 14.787 mL, 1 cup = 236.588 mL |

**Unit conversion:** every unit is converted to mL first, then from mL to the target unit (`convert()` in `core.cpp`). Adding a new unit is one line in `mlPerUnit()`.

**The 3D view needs no 3D engine.** A cylinder looks the same from every side, so the only thing that changes the picture is the tilt angle *t*:
- each circle becomes an ellipse whose height is (width · sin *t*), and
- every vertical length shrinks by cos *t*.

`paint3D()` in `gui.cpp` draws exactly that with ordinary 2D shapes, so it's a true orthographic projection of the 3D cylinder.

## Project structure

| File | What's in it |
|---|---|
| `core.h` / `core.cpp` | All the math, unit conversion, kitchen-amount rounding, saving/loading/deleting items, self-checks. Plain C++, no Qt. |
| `project.cpp` | Console version (text menu). |
| `gui.cpp` | Qt main window, the new-item dialog, and the 2D/3D diagram widget (`QPainter`). |
| `photo.h` / `photo.cpp` | Camera capture (Qt Multimedia), the request to the local AI (Ollama), reading its answer, and the "Is this your item?" screen. |
| `CMakeLists.txt` / `build.ps1` | Build files. |
| `docs/` | Screenshots. |

Saved items go in `items.txt` next to the program, one per line: `name|diameterCM|heightCM`.

## Building and running (Windows)

### Requirements
- **Qt 6.10.3 for MinGW 64-bit**, with the *Qt Multimedia* add-on, plus Qt's MinGW 13.1 compiler. Either install them with the official Qt installer, or without a Qt account:
  ```powershell
  pip install aqtinstall
  python -m aqt install-qt windows desktop 6.10.3 win64_mingw -m qtmultimedia -O C:\Qt
  python -m aqt install-tool windows desktop tools_mingw1310 -O C:\Qt
  ```
- **CMake** 3.21 or newer.
- **Ollama** (only for the photo feature): https://ollama.com, then download the vision model (about 6 GB):
  ```powershell
  ollama pull qwen3-vl:8b-instruct
  ```

### Build and run
```powershell
.\build.ps1
.\build\FillHelper.exe          # Qt app
.\build\FillHelperConsole.exe   # console version
```
`build.ps1` assumes Qt is in `C:\Qt`; change the two paths at the top if it's elsewhere.

Everything except the photo lookup works without Ollama. If Ollama isn't running, the app says so and offers to type the dimensions instead.

## Testing

- **Self-checks run every time either program starts** (`runSelfChecks()` in `core.cpp`, `photoSelfCheck()` in `gui.cpp`). They cover:
  - volume and fill height
  - unit conversions in both directions
  - the kitchen-amount rounding, e.g. 6.25 mL → "1¼ tsp"
  - reading the AI's answer, including throwing away bad or repeated entries

  If any check fails, the program stops immediately.
- **Checked by hand:**
  - 5 g creatine = 6.25 mL = 1.27 tsp
  - 500 mL in an 8 × 20 cm bottle fills 9.95 cm
  - 8 cups in a 24 cm pot fills 4.2 cm (30%)
- **AI lookup:** a test image of a labeled 32 oz Nalgene bottle came back as "Nalgene 32 oz Wide Mouth, 946 mL" in about 30 seconds on an RTX 4070 laptop.

## Limitations

- Containers are treated as straight cylinders. Tapered cups or bottles with a narrow neck will be off somewhat.
- Densities of powders are approximate: they vary by brand and how tightly the powder is packed.
- The local AI model has no internet access. It identifies items from the label and its own knowledge, so its sizes are estimates. That's why the app always lets you check and edit them before saving.
- For powders that dissolve (like creatine), the diagram shows the powder's own volume, which is tiny. The useful answer is the teaspoon amount.

## How it was made

I wrote the first version of the core math in C++: structs for the container and ingredient, volume, grams-to-mL and fill height. I worked alongside an AI coding assistant (Claude Code), which:
- reviewed my code and pointed out bugs, such as a multi-character `'ml'` constant and an mL-vs-cm comparison;
- did the larger restructuring: the console menu, the Qt GUI, camera and AI integration, the 3D view and the build setup.

# pdf

Loads `nova.svg` and writes it as a one-page vector PDF (`out/nova.pdf` from the bytes, `out/nova-saved.pdf` directly), as a raster PDF at 96 dpi (`out/nova-raster.pdf`) and as a vector PDF with the text embedded as real text (`out/nova-text.pdf`).

Page: https://mohammadraziei.github.io/novasvg/docs/pdf

Inputs: nova.svg

Run it in a folder that holds `nova.svg` (there is one in `data/`):

```bash
# Python
pip install novasvg
python python/main.py

# C++: build it with the CMake recipe of the install page, then run the program in the same folder
```

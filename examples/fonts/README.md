# fonts

Leaves the installed fonts out, registers `DejaVuSans.ttf`, measures a run of text with it and renders a document whose `<text>` names that family as `out/hello.png`.

Page: https://mohammadraziei.github.io/novasvg/docs/fonts

Inputs: DejaVuSans.ttf

Run it in a folder that holds `DejaVuSans.ttf` (there is one in `data/fonts/`):

```bash
# Python
pip install novasvg
python python/main.py

# C++: build it with the CMake recipe of the install page, then run the program in the same folder
```

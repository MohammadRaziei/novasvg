# image

Renders `nova.svg` 200 pixels wide, paints a bar into the pixels through the NumPy view of the image, encodes it in memory, and draws the document onto an image made from a NumPy array.

Page: https://mohammadraziei.github.io/novasvg/docs/image

Python only: the image of Python is a NumPy, Pillow and DLPack interface (`image.numpy()`); C++ reads the pixels with `image.data()`.

Inputs: nova.svg

```bash
pip install novasvg numpy
python python/main.py
```

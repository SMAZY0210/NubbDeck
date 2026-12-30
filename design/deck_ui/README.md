# UI design

Source of the NubbDeck UI design canvas:
https://claude.ai/artifact/QFfJcbd6tkZo5fK14ho6L9

- `project/` holds one `.dc.html` file per artboard plus `canvas.json`, which places them on the canvas.
  These are canvas source files: opened straight in a browser they won't look the same as on the canvas.
  To get images or a PDF, use Share > Export on the canvas page.
- `gen_design.py` generates every artboard. Edit it and run:

```
python design/deck_ui/gen_design.py design/deck_ui/project
```

Screen sizes and positions in the artboards match the 480 x 320 panel. The device layout board
uses the PCB coordinates at 6.536 px per mm.

# Learning app exchange

Krita Studio and the learning app exchange assignments through a folder in the
tablet's shared storage:

    Krita Studio/learning-exchange/
      in/      written by the learning app
      work/    pictures being worked on (Krita Studio only)
      out/     written by Krita Studio

## in/: an assignment

A folder for each assignment. Its name is the assignment's id and comes back
in `out/`. Everything in it is optional:

| File | Meaning |
|---|---|
| `assignment.json` | see below |
| `brief.md` or `brief.txt` | the task, shown as plain text |
| `template.png` (`.jpg`), or any `.kra`, `.ora`, `.psd` | what the picture starts from |
| other pictures | references, placed beside the picture (up to 8) |

    {
      "title": "Still life with one light",
      "brief": "Three objects, thirty minutes.",
      "width": 3200, "height": 2000, "resolution": 300,
      "template": "start.kra",
      "references": ["cup.jpg", "lamp.jpg"]
    }

`template` and `references` are names of files in the same folder; anything
else is ignored. Without a template or a size the picture is 3200 x 2000.
Write the folder under another name first and rename it when it is complete.

Loose files in `in/` work too: files with the same name make one assignment.

## out/: what is handed in

    out/<id>/stage-01.png, stage-02.png ...   "Save a stage"
    out/<id>/final-01.png, final-02.png ...   "Hand in"
    out/<id>/result.json

    {
      "version": 1,
      "assignment": "still-life",
      "title": "Still life with one light",
      "files": [
        {"file": "stage-01.png", "kind": "stage", "saved": "2026-12-25T19:00:00Z", "width": 3200, "height": 2000},
        {"file": "final-01.png", "kind": "final", "saved": "2026-12-25T19:40:00Z", "width": 3200, "height": 2000}
      ]
    }

Pictures are sRGB PNG files. `result.json` is written after them and replaced
in one go, so an app can watch for it alone. Nothing is ever overwritten; the
last entry of kind `final` is the current one.

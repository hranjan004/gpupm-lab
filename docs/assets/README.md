# Animation sources and accessible alternatives

These assets are rendered locally from executable output or recorded test evidence.
Playback pacing is editorial and must not be interpreted as hardware timing.

| Animation | Data source | Static or text alternative |
|---|---|---|
| [CLI session](native-demo.gif) | `build/pmctl --emulate demo` executed by the renderer | [PNG](native-demo-still.png), [text](native-demo.txt) |
| [DVFS sequence](dvfs-sequence.gif) | `scripts/trace-model.c` compiled with `core/pm_model.c` | [PNG](dvfs-sequence-still.png), [CSV](transition-trace.csv) |
| [Guest validation](guest-validation.gif) | Selected result lines from `docs/evidence/guest-console.txt` | [PNG](guest-validation-still.png), [full log](../evidence/guest-console.txt) |

The terminal-style animations are rendered presentations, not screen recordings.
The guest animation is explicitly a replay of a recorded run, not a new QEMU run.
No results are synthesized by the renderer. It preserves the original text of
selected result lines and wraps long lines to fit the panel.

From the repository root, build with `make`, install
`scripts/requirements-docs.txt` in a Python virtual environment, then run
`python3 scripts/render-readme.py`. Set `DOCS_FONT` to a local monospace font file
if Menlo or DejaVu Sans Mono is unavailable. The renderer writes three looping
GIFs, final-frame PNGs, a text capture and a CSV trace. It fails if the demo,
trace compilation, model invariant or trace execution fails.

These are small repository assets; they do not require a hosted animation service.

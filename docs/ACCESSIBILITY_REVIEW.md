# Desktop accessibility review

The current charcoal palette was checked using the WCAG relative-luminance contrast formula on 2026-11-24. Ratios below are foreground against each page surface:

| Text color | Base `#141416` | Panel `#202023` | Raised `#28282C` |
|---|---:|---:|---:|
| Primary `#E3E0DD` | 13.99:1 | 12.36:1 | 11.17:1 |
| Muted `#A3A0A0` | 7.09:1 | 6.26:1 | 5.66:1 |
| Cool label/focus `#AAB7C7` | 9.03:1 | 7.98:1 | 7.21:1 |
| Quiet/disabled `#929097` | 5.83:1 | 5.15:1 | 4.66:1 |

The quiet value replaces `#77757B`, which measured only 3.23:1 on the raised surface. The desktop has functional page labels alongside poetic names, visible keyboard focus styles, Alt+1–5 page shortcuts, scrollable narrow layouts, and 100/125/150% text scaling. Windows-rendered screenshots at 720×600 logical pixels and 150% text were inspected for all five pages.

On 2026-11-24, a Qt accessibility audit queried the actual visible controls on each of the five desktop pages. It found 37 controls with nonempty accessible names, verified Alt+1 through Alt+5 page selection, and completed 42 synthetic Tab focus transitions across all five pages without a stalled or hidden focus target. The audit runs with `dwsm_desktop --library build/accessibility-check.sqlite --accessibility-audit` and is included in CTest. Read-only path fields, preset/project fields and two identically captioned WAV chooser buttons now have distinct accessible names. Plain-text editors use Tab for focus traversal.

The desktop launched and rendered a screenshot with an isolated test library after rebuilding. The user reported a white, unresponsive window when opening the earlier build, then confirmed the rebuilt application displays normally and supplied a screenshot. They also manually verified that Alt+number switches pages. A human Tab traversal and actual spoken output remain unverified; the native computer-control pipe was unavailable and the user did not enable Windows Narrator. This is a code-level name/focus check plus a manual shortcut check, not a full accessibility certification. Destructive device-write dialog review remains open because the V1.2 command mapping is unverified and those dialogs do not exist.

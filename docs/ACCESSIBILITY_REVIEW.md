# Desktop accessibility review

The current charcoal palette was checked using the WCAG relative-luminance contrast formula on 2026-11-24. Ratios below are foreground against each page surface:

| Text color | Base `#141416` | Panel `#202023` | Raised `#28282C` |
|---|---:|---:|---:|
| Primary `#E3E0DD` | 13.99:1 | 12.36:1 | 11.17:1 |
| Muted `#A3A0A0` | 7.09:1 | 6.26:1 | 5.66:1 |
| Cool label/focus `#AAB7C7` | 9.03:1 | 7.98:1 | 7.21:1 |
| Quiet/disabled `#929097` | 5.83:1 | 5.15:1 | 4.66:1 |

The quiet value replaces `#77757B`, which measured only 3.23:1 on the raised surface. The desktop has functional page labels alongside poetic names, visible keyboard focus styles, Alt+1–5 page shortcuts, scrollable narrow layouts, and 100/125/150% text scaling. Windows-rendered screenshots at 720×600 logical pixels and 150% text were inspected for all five pages.

This is a palette/layout check, not a full accessibility certification. A live keyboard sequence, screen-reader naming pass, and destructive device-write dialog review remain open. There are no device-write dialogs yet because the V1.2 command mapping is unverified.

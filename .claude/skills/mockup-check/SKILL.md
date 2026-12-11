---
name: mockup-check
description: Measure a Lockstep v2 mockup (.scratch/elektron-drums-v2/mockup/vN-*.html) on its four pages before saying it is done - overlapping texts, text past the right margin, sizes off the type scale, colours used, click targets under 24 px, console errors. Use after every edit of a v2 mockup, and when the user asks to check or verify one.
---

# mockup-check

A v2 mockup is not done until this check is clean on the four pages. It replaces the by-hand JavaScript of
v19 to v24: same measures every time, nothing forgotten.

## Steps

1. Open the mockup in the built-in browser by its `file:///` URL (navigate again after every edit: a
   reload of the `data:` snapshot keeps the old file).
2. `resize_window` 1648 x 888: the 1600 x 840 screen and its 24 px padding at 1:1.
3. `read_console_messages` with `onlyErrors: true`. Any error fails the check.
4. Read `check.js` beside this file and pass its whole text to `javascript_tool`. It draws each view (`track`,
   `pattern`, `mix`, `library`), measures it, and gives the first view back.
5. Read the report:
   - `ok`: true only if no view has an error, an overlap, a text past 1584, a size off 13/15/18/22/26 or a target
     under 24 x 24.
   - per view: `overlaps` (both texts and their boxes), `pastRight`, `offSizes` (size: a few of its texts),
     `colours` (count per colour: a new one is a new meaning, check it against the one-meaning-per-colour rule),
     `smallTargets` and `smallCount`.
6. Interactions the edit touched: drive them through `javascript_tool` on the mockup's own state and functions,
   then run step 4 again, since a popover, a confirm or a hover cue can collide with what is under it. Show hover
   cues with `dispatchEvent(new MouseEvent('mouseenter'))`.
7. One `computer` screenshot for the eye, zooming where the edit was.
8. `resize_window` preset `desktop` before ending the turn.

## Reporting

Say which views were checked, what the report found, and what was fixed. A failure the edit did not cause is named,
not silently fixed. Report a measured number, never "looks fine".

## Limits

- Texts only for overlaps: a text over a drawn box (a cell, a meter) is not caught; the screenshot is.
- A target's size counts its `::before` hit zone (v24's CSS). A drawn control under a hit zone of its own (Mix's
  M and S) is judged by the zone the pointer meets at its centre, not by its drawing.
- Views and sizes are constants at the top of `check.js`: change them there when the mockup changes.

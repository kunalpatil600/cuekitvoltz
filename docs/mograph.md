# Motion graphics

The primitives launch and pitch films are built from: typed and scrambled labels, rolling counters, a
cursor that decides, halftone fields, one shape that becomes every state, one item multiplying into a
grid, kinetic word swaps and a 2D camera. All are pure functions of the frame.

```tsx
track(v0, [[at, value, spring?], …], fps)        // a value retargeted many times, each change on its own spring (no jumps)
zoomTrack(z0, keys, fps)                          // zoom interpolated in log space (even-feeling zooms)
vis(f, fps, at, out?)                             // { opacity, blur, y, shown }: content enters on a spring, exits short and early
<Typewriter text at cps={28} /> | <Typewriter takes={[{ at, text }, …]} />   // caret blinks 2.4 Hz idle; takes retype the slot (URL bars)
<Scramble text="SHELVES SCANNED" at dur seed />   // glyphs cycle on twos then lock left→right (spec labels, "decipher")
<Odometer value={tween(…)} final={4000} format={{ comma, prefix, suffix, decimals }} />   // rolling digits, carry-only roll, tabular
const cur = cursorPath([{ at, x, y, click? }, …], fps); <Cursor path={cur} label="agent" color />   // bowed path, lean, trail, press, ripple
cur.clickAt(i)                                    // the press frame of waypoint i: cue the UI response and the click SFX on it
<DotField width height gap at speed origin mask={url} maskAt maskColor outside shimmer />   // halftone bloom; a mask image assembles a mark
<MorphBox states={[{ at, x, y, w, h, r, bg, border, content, spring }, …]} ghost stretch={1} />   // one shape becomes every state
<Multiply width height cols rows at cell={(i, hero) => …} heroScale zoomOut zoomOutAt />   // one item → a grid of hundreds
<WordSwap words={[{ at, text, bg, color, type }, …]} size until />   // one huge word at a time, bg flips on the beat
<Camera2D x={track(…)} y={…} zoom={zoomTrack(…)}>world in px</Camera2D>
<Glide>slow-moving text</Glide>  or  transform: `scale(s) ${glide}`   // anti-jitter tilt: text under slow moves stops snapping to pixels
```

## Notes

- **One object changes shape** rather than a fade between pictures: drive a whole sequence with one
  `MorphBox`. Its leading edge runs on a stiffer spring than the trailing edge, so it stretches as it
  moves; `ghost` leaves a dashed outline where the previous state was.
- **Cursor:** x and y run on different springs, so the path bows instead of sliding along a ruler. The
  press lands 0.15 s after arrival; use `clickAt(i)` to cue the UI response and the click sound.
- **Typewriter** is a clock: characters advance linearly, ~0.035 s each. Retyping takes delete only the
  part that differs.
- **Odometer:** a digit only rolls while the one below it carries, so the magnitude reads first. Slots
  are sized to the final value.
- **Zoom** in log space (`zoomTrack`): each doubling takes the same time.
- **Glide:** while a transform is axis-aligned, Chrome snaps glyphs to whole pixels, so slowly moving
  text steps 1 px at a time. A tilt of ~0.034° removes it (measured: step jitter 0.42 px → 0.16 px). Never
  put `will-change: transform` on text. Technique from Remocn (MIT).

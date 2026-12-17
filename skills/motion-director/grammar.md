# Motion grammar: the numbers

Studio defaults, gathered 2026-12-05 from open-source launch-film skills (product-launch-motion,
claude-motion, claude-video-2, motion-graphics-skills, Remocn) and checked against
reference launch films (startup launch films and hardware reveals). Deviate on purpose, never by accident. At 30 fps, 1 frame = 0.033 s.

## The two failure modes

- **Slideshow (dump, then freeze):** everything arrives at once, then nothing happens for 3 s. Symptoms:
  one stagger at the scene start and nothing after; timeline finished by 15 % of the shot; reveals cued
  to the shot start instead of to words. Cure: cue each piece to the word that earns it, weight arrivals
  to the back half, give every shot ≥ 2 events.
- **Screensaver (everything drifting forever):** six things on six slow loops, none finishing, the frame
  still moving at the cut. Cure: bound every move, let at most one element carry residual life, end the
  last move before the last frame.
- Target in between: several cued events, each completes, then a still read.

## Entrances, exits, holds

| Thing | Number |
|---|---|
| Entrance (card, line of type) | 0.24–0.38 s (8–11 frames); big object 0.34–0.40 s; hairline draw-on 0.22 s |
| Exit | about half the entrance (0.12–0.2 s), `ease.in`, starts early |
| Big camera move | 0.8–1.2 s, `inOut` |
| Entrance channels | opacity **plus** 10–28 px travel (or scale 0.86–0.99); never opacity alone, never scale up from 0 |
| Overshoot | rationed: cursor press recovery, a state flip (check, badge), one hero punctuation. Max ~4 % |
| Reading hold | 0.4 s + 0.2 s per word (≥ 1.2 s for a line, ≥ 2 s for the final line) |
| Something visibly changes | at least every 1 s; every 0.5–1 s in the first 3 s |
| Shortest thing on screen | 0.3 s (except intentional single-frame hits) |
| Typing | ~0.035 s per character, caret blink ~2.4 Hz when idle; a clock is linear, never eased |
| Counter | count 1.2 s, hold 1.5 s; tabular figures; bigger numbers get a longer window |

## Stagger

| Content | Offset |
|---|---|
| Sub-parts of one object (icon, label, meta) | 0.02 s (1 frame) |
| Cells in a row, chips | 0.03–0.04 s |
| List rows you can count | 0.05–0.06 s |
| Items you want counted (2–4 only) | 0.10–0.15 s |
| Words in a line | ~0.09 s |

Check `offset × (n − 1) + duration` finishes before the next word cue. Stagger in reading order. Items that
are each word-cued get placed by hand from `VO.word()`, not by a stagger.

## Easing by job

| Job | Kit |
|---|---|
| Entrance (default) | `ease.out` (power3-like) or `springs.snappy` |
| Secondary entrance | softer `ease.out`, must not outrank the hero |
| Exit | `ease.in`, shorter |
| Camera, long travel, parallax | `ease.inOut` |
| State flip / confirmation | `springs.pop` (the one sanctioned bounce) |
| Arrival out of a fast move | `expo`-style out + motion blur |
| Typewriter, blink, counter clock | linear |
| Text swap | sequential: old out on `ease.in` (0.16 s), new in after it ends; never a crossfade of two words |

## Anticipation, arcs, edges

- Anticipation on committed moves only (cursor to a button, a card docking): ~8 px back, 0.05 s. Never on text.
- Cursor and object travel: x and y on different durations/eases so the path bows. A ruler-straight path is
  the clearest tell of a fake cursor. Pause 0.15 s before a click; the UI answers within 0.1 s.
- Stretchy UI (tab pill, toggle knob, liquid bar): leading edge on a stiff spring, trailing edge on a soft
  one; width = right − left.
- Springs that must *arrive* at time T start ~0.3 s earlier.

## Continuity (what reads as "designed")

- **One object changes shape** rather than a fade from one picture to another: a button becomes a player, a
  card opens into a workspace, bars become a line. Content inside a morphing container swaps with a short
  blur (exit short and early, enter on a spring) so text never double-prints.
- A faint **ghost** of the start state (dashed outline) shows where the change came from. Shared elements
  move, they are never duplicated.
- **Pull-backs reveal scale**: one card → a grid of hundreds → a texture.
- Every transition is motivated by an object on screen. No generic wipes.
- Camera zoom is interpolated in log space (linear zoom feels wrong); the camera frames each state so it
  fills the frame. Empty frames are a bug.

## Rhythm across shots

- Never the same camera move on two adjacent shots: locked → push → locked → orbit → locked.
- Alternate busy and still. A 45 s film ≈ three dense product shots, four near-still ones, two type frames.
- One **breath** per film (a 2–4 s hold) and one **burst** (3–4 cuts on consecutive beats).
- Vary shot lengths (long, short, short, long). Cut on action: the incoming move starts 2–4 frames before
  the cut.
- Overlap scenes: the next one starts drawing before the last has fully left. Hard gaps read as loading.
- One hero moment per film; build to it, don't spend it early.
- 3D only at peaks: at most one big 3D beat per 5–10 s. FOV 30–45° reads premium, 60–75° energetic;
  holding push 0.5–2 % per second.

## Composition and type

- One focal point per frame; the dominant element ≥ 3× the next. The accent marks the point of the frame.
- Max ~6 words on screen at once; words are labels, not sentences. Hang text off a margin; centre only by
  choice.
- Display type big and tight (−0.02 to −0.045 em, line-height 1.0); mono labels uppercase,
  0.2–0.24 em tracking, muted. Anything the viewer must read goes big.
- Frame 0 is designed (it is the thumbnail). No accidental near-misses (a line 6 px from an edge).
- Text under a slow scale/translate jitters 1 px (Chrome snaps glyphs to pixels while the transform is
  axis-aligned): wrap it in `<Glide>` on text that moves slowly. Never `will-change` on text.

## Sound follows picture

- Music first when the film is music-driven: pick the track, measure its beat grid, put cuts and hits on
  its grid, land the drop on the hero beat.
- Every UI event gets a sound placed by its **peak**, not its start. One riser, one impact per film.
  A bar of near-silence before the reveal.

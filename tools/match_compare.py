"""Compare a reference still with a render from the matched camera (city / set rebuilds).

    tts/.venv/bin/python -I tools/match_compare.py <ref.jpg> <render.png> [--out x.jpg] [--ref-crop x,y,w,h] [--grid 4x3]

Writes one sheet: reference | render | 50 % blend | edge overlay (reference edges red, render edges cyan), and prints a
skyline profile (where the sky ends, per column: building heights/positions as numbers), a
grid of mean colours (reference vs render, in sRGB) with the difference per cell, so "the road is too dark" or "the
towers are too white" becomes a number instead of a feeling. --ref-crop cuts the browser UI off a screen recording.
Both images are fitted to the same size; give the render the reference's aspect ratio (match the camera, not the crop).
"""
import argparse
import sys

import cv2
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument('ref')
ap.add_argument('render')
ap.add_argument('--out', default=None)
ap.add_argument('--ref-crop', default=None)
ap.add_argument('--grid', default='4x3')
ap.add_argument('--width', type=int, default=960)
a = ap.parse_args()

ref = cv2.imread(a.ref)
ren = cv2.imread(a.render)
if ref is None or ren is None:
    sys.exit('cannot read one of the images')
if a.ref_crop:
    x, y, w, h = map(int, a.ref_crop.split(','))
    ref = ref[y:y + h, x:x + w]
W = a.width
H = round(W * ref.shape[0] / ref.shape[1])
if abs(ren.shape[1] / ren.shape[0] - ref.shape[1] / ref.shape[0]) > 0.02:
    print(f'warning: aspect differs (ref {ref.shape[1] / ref.shape[0]:.3f}, render {ren.shape[1] / ren.shape[0]:.3f}); '
          'set the render size/FOV to the reference, or the overlay lies', file=sys.stderr)
ref = cv2.resize(ref, (W, H), interpolation=cv2.INTER_AREA)
ren = cv2.resize(ren, (W, H), interpolation=cv2.INTER_AREA)

blend = cv2.addWeighted(ref, 0.5, ren, 0.5, 0)


def edges(img):
    g = cv2.GaussianBlur(cv2.cvtColor(img, cv2.COLOR_BGR2GRAY), (3, 3), 0)
    return cv2.Canny(g, 60, 140) > 0


er, en = edges(ref), edges(ren)
eo = (cv2.cvtColor(cv2.cvtColor(ref, cv2.COLOR_BGR2GRAY), cv2.COLOR_GRAY2BGR) * 0.35).astype(np.uint8)
eo[er] = (40, 40, 255)
eo[en] = (255, 220, 40)
eo[er & en] = (255, 255, 255)

gx, gy = map(int, a.grid.lower().split('x'))
print(f'mean colour per cell (ref -> render, sRGB hex; dL = render lightness minus ref, x{gx} cols, {gy} rows):')
labref = cv2.cvtColor(ref, cv2.COLOR_BGR2LAB).astype(float)
labren = cv2.cvtColor(ren, cv2.COLOR_BGR2LAB).astype(float)
bad = []
for j in range(gy):
    row = []
    for i in range(gx):
        sl = (slice(j * H // gy, (j + 1) * H // gy), slice(i * W // gx, (i + 1) * W // gx))
        cr = ref[sl].reshape(-1, 3).mean(0)[::-1]
        cn = ren[sl].reshape(-1, 3).mean(0)[::-1]
        dl = (labren[sl][..., 0].mean() - labref[sl][..., 0].mean()) * 100 / 255
        db = np.linalg.norm(labren[sl].reshape(-1, 3).mean(0) - labref[sl].reshape(-1, 3).mean(0)) * 100 / 255
        row.append(f'#{int(cr[0]):02x}{int(cr[1]):02x}{int(cr[2]):02x}->#{int(cn[0]):02x}{int(cn[1]):02x}{int(cn[2]):02x} dL{dl:+4.0f}')
        if db > 12:
            bad.append((j, i, dl, db))
        cv2.rectangle(blend, (i * W // gx, j * H // gy), ((i + 1) * W // gx - 1, (j + 1) * H // gy - 1), (255, 255, 255), 1)
    print('  ' + '  '.join(row))
# skyline: per column, where the sky ends (first non-sky row from the top). Sky = bright, blue-leaning, smooth.
def sky_line(img):
    hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV).astype(float)
    b, g, r = [img[..., c].astype(float) for c in range(3)]
    smooth = cv2.blur(cv2.Laplacian(cv2.cvtColor(img, cv2.COLOR_BGR2GRAY), cv2.CV_32F).__abs__(), (9, 9)) < 6
    sky = (hsv[..., 2] > 140) & (b >= r - 4) & smooth
    sky = cv2.morphologyEx(sky.astype(np.uint8), cv2.MORPH_OPEN, np.ones((5, 5), np.uint8)) > 0
    line = np.zeros(sky.shape[1], int)
    for x in range(sky.shape[1]):
        col = sky[:, x]
        nz = np.where(~col)[0]
        line[x] = nz[0] if len(nz) else sky.shape[0]
    return line


lr, ln = sky_line(ref), sky_line(ren)
d = ln - lr   # + = render skyline lower (buildings too short / missing)
print(f'skyline: mean |error| {np.abs(d).mean() / H * 100:.1f} % of height; per eighth of the width (+ = render too low/short, - = too tall):')
print('  ' + '  '.join(f'{v / H * 100:+5.1f}%' for v in [d[i * W // 8:(i + 1) * W // 8].mean() for i in range(8)]))
for x in range(W):
    cv2.circle(blend, (x, int(lr[x])), 1, (40, 40, 255), -1)
    cv2.circle(blend, (x, int(ln[x])), 1, (255, 220, 40), -1)
# structure: edges within 3 px both ways (F1); foliage inflates this, read it with the skyline
k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7))
rec = (er & (cv2.dilate(en.astype(np.uint8), k) > 0)).sum() / max(1, er.sum())
pre = (en & (cv2.dilate(er.astype(np.uint8), k) > 0)).sum() / max(1, en.sum())
print(f'edges F1 (3 px): {200 * rec * pre / max(1e-6, rec + pre):.0f} %')
if bad:
    print('cells off by colour (dE > 12): ' + ', '.join(f'r{j}c{i} dL{dl:+.0f}' for j, i, dl, _ in bad))

lab = lambda im, t: cv2.putText(im.copy(), t, (12, 28), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2, cv2.LINE_AA)  # noqa: E731
sheet = np.vstack([np.hstack([lab(ref, 'reference'), lab(ren, 'render')]),
                   np.hstack([lab(blend, '50% blend + skylines (red ref, cyan render)'), lab(eo, 'edges: red ref, cyan render, white both')])])
out = a.out or a.render.rsplit('.', 1)[0] + '.compare.jpg'
cv2.imwrite(out, sheet, [cv2.IMWRITE_JPEG_QUALITY, 88])
print('sheet:', out)

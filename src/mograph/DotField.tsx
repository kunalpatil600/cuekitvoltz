import React, { useEffect, useLayoutEffect, useRef, useState } from 'react';
import { cancelRender, continueRender, delayRender, useCurrentFrame, useVideoConfig } from 'remotion';
import { useTheme } from '../theme/theme';

// A halftone dot field on a canvas: dots bloom outward from an origin (one dot → the whole grid), and an
// optional mask image (a logo or shape, dark = dot) shapes them, so a mark can assemble out of dots and
// dissolve back. Everything is a function of the frame; the mask is sampled once.
//
//   <DotField width={1080} height={1080} gap={26} at={20} speed={900} mask={logoUrl} maskAt={60} />

export type DotFieldProps = {
  width: number; height: number;
  /** grid pitch in px */
  gap?: number;
  /** dot radius as a fraction of the pitch at full size (0.5 = touching) */
  fill?: number;
  color?: string;
  /** second colour for dots inside the mask (default: color) */
  maskColor?: string;
  /** bloom: starts at frame `at` from `origin` (px), radius grows at `speed` px/s with a soft edge */
  at?: number; speed?: number; origin?: [number, number]; edge?: number;
  /** a URL of an image; dark pixels become big dots, light pixels small ones */
  mask?: string;
  /** frame the mask takes over (dots resize to the mask over `maskDur` frames) */
  maskAt?: number; maskDur?: number;
  /** dot size outside the mask once it is on (0 = vanish) */
  outside?: number;
  /** gentle per-dot shimmer amplitude (0-1); pure function of frame and position */
  shimmer?: number;
};

export const DotField: React.FC<DotFieldProps> = ({
  width, height, gap = 24, fill = 0.42, color, maskColor, at = 0, speed = 1200, origin, edge = 140,
  mask, maskAt = Infinity, maskDur = 18, outside = 0.18, shimmer = 0,
}) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const theme = useTheme();
  const ref = useRef<HTMLCanvasElement>(null);
  const [lum, setLum] = useState<{ data: Uint8ClampedArray; w: number; h: number } | null>(null);
  const [handle] = useState(() => (mask ? delayRender(`DotField mask ${mask}`) : null));

  useEffect(() => {
    if (!mask) return;
    const img = new Image();
    img.crossOrigin = 'anonymous';
    img.onload = () => {
      const c = document.createElement('canvas');
      c.width = Math.ceil(width / gap); c.height = Math.ceil(height / gap);
      const ctx = c.getContext('2d', { willReadFrequently: true });
      if (!ctx) return cancelRender(new Error('DotField: no 2D canvas'));
      // contain the image in the grid
      const s = Math.min(c.width / img.width, c.height / img.height);
      const w = img.width * s, h = img.height * s;
      ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, c.width, c.height);
      ctx.drawImage(img, (c.width - w) / 2, (c.height - h) / 2, w, h);
      setLum({ data: ctx.getImageData(0, 0, c.width, c.height).data, w: c.width, h: c.height });
    };
    img.onerror = (e) => cancelRender(e);
    img.src = mask;
  }, [mask, width, height, gap]);
  useEffect(() => { if (handle !== null && lum) continueRender(handle); }, [lum, handle]);

  useLayoutEffect(() => {
    const cv = ref.current;
    if (!cv) return;
    const ctx = cv.getContext('2d');
    if (!ctx) return;
    ctx.clearRect(0, 0, width, height);
    const [ox, oy] = origin ?? [width / 2, height / 2];
    const radius = ((f - at) / fps) * speed;
    const m = Math.min(1, Math.max(0, (f - maskAt) / maskDur));
    const mEase = m * m * (3 - 2 * m);
    const cols = Math.ceil(width / gap), rows = Math.ceil(height / gap);
    const base = color ?? theme.text;
    for (let j = 0; j < rows; j++) {
      for (let i = 0; i < cols; i++) {
        const x = (i + 0.5) * gap, y = (j + 0.5) * gap;
        const d = Math.hypot(x - ox, y - oy);
        let s = Math.min(1, Math.max(0, (radius - d) / edge));
        if (s <= 0) continue;
        s = s * s * (3 - 2 * s);
        let inMask = 0;
        if (lum && mEase > 0) {
          const k = (Math.min(lum.h - 1, j) * lum.w + Math.min(lum.w - 1, i)) * 4;
          inMask = 1 - (lum.data[k] * 0.3 + lum.data[k + 1] * 0.59 + lum.data[k + 2] * 0.11) / 255;
          s *= 1 - mEase + mEase * (outside + (1 - outside) * inMask);
        }
        if (shimmer) s *= 1 - shimmer * 0.5 * (1 + Math.sin(f * 0.15 + i * 0.7 + j * 1.3));
        const r = s * fill * gap;
        if (r < 0.3) continue;
        ctx.fillStyle = inMask > 0.5 && maskColor ? maskColor : base;
        ctx.beginPath();
        ctx.arc(x, y, r, 0, Math.PI * 2);
        ctx.fill();
      }
    }
  });

  return <canvas ref={ref} width={width} height={height} style={{ display: 'block', width, height }} />;
};

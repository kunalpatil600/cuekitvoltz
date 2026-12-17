import React, { useEffect, useLayoutEffect, useMemo, useState } from 'react';
import { useThree } from '@react-three/fiber';
import { cancelRender, continueRender, delayRender } from 'remotion';
import * as THREE from 'three';
import { Anim } from './Anim';
import type { N, V3M } from './time';

// A still photo turned into 2.5D: a dense plane displaced by its depth map (white = near), so a moving
// <Scene3D> camera gets real parallax: the "3D photo" push-in / drift. Unlit, so the photo keeps its
// colours. Depth maps: any greyscale image the photo's size, e.g. from Depth Anything V2.
// Keep camera moves modest: at depth edges the mesh stretches instead of revealing what's behind.

export type DepthPhotoProps = {
  /** URL of the photo */
  src: string;
  /** URL of its depth map (greyscale, white = near; same aspect as the photo); omit for a flat card */
  depth?: string;
  /** respect the photo's alpha (a cut-out layer floating in front of a plate) */
  transparent?: boolean;
  /** height of the photo plane in scene units (width follows the photo's aspect); default 2 */
  height?: number;
  /** how far the nearest pixel comes forward, as a fraction of `height` (default 0.3) */
  amount?: number;
  /** shapes the depth before displacing: < 1 pushes more of the image forward, > 1 flattens the background */
  curve?: number;
  /** mesh resolution along the longer side (default 360) */
  segments?: number;
  position?: V3M;
  /** degrees, XYZ order */
  rotation?: V3M;
  scale?: N | V3M;
  visible?: N;
};

/** Camera distance at which a plane `height` tall fills a frame vertically (fov in degrees). */
export const photoDistance = (height: number, fov = 30) => height / 2 / Math.tan((fov * Math.PI) / 360);

const loadImage = (url: string) => new THREE.ImageLoader().loadAsync(url);

type Loaded = { photo: THREE.Texture; aspect: number; depth: { data: Uint8ClampedArray; w: number; h: number } | null };

export const DepthPhoto: React.FC<DepthPhotoProps> = ({
  src, depth, transparent = false, height = 2, amount = 0.3, curve = 1, segments = 360, position, rotation, scale, visible,
}) => {
  const advance = useThree((s) => s.advance);
  const [loaded, setLoaded] = useState<Loaded | null>(null);
  const [handle] = useState(() => ({ id: delayRender(`DepthPhoto ${src}`) as number | null }));

  useEffect(() => {
    let live = true;
    Promise.all([loadImage(src), depth ? loadImage(depth) : Promise.resolve(null)]).then(([img, dimg]) => {
      if (!live) return;
      const photo = new THREE.Texture(img);
      photo.colorSpace = THREE.SRGBColorSpace;
      photo.anisotropy = 8;
      photo.needsUpdate = true;
      if (!dimg) {
        setLoaded({ photo, aspect: img.width / img.height, depth: null });
        return;
      }
      const c = document.createElement('canvas');
      c.width = Math.min(dimg.width, 1024);
      c.height = Math.round((c.width * dimg.height) / dimg.width);
      const ctx = c.getContext('2d', { willReadFrequently: true });
      if (!ctx) throw new Error('DepthPhoto: no 2D canvas');
      ctx.drawImage(dimg, 0, 0, c.width, c.height);
      setLoaded({ photo, aspect: img.width / img.height, depth: { data: ctx.getImageData(0, 0, c.width, c.height).data, w: c.width, h: c.height } });
    }, (e) => cancelRender(e));
    return () => {
      live = false;
    };
  }, [src, depth]);

  const mesh = useMemo(() => {
    if (!loaded) return null;
    const w = height * loaded.aspect;
    const seg = loaded.depth ? segments : 1;
    const sx = loaded.aspect >= 1 ? seg : Math.max(1, Math.round(seg * loaded.aspect));
    const sy = loaded.aspect >= 1 ? Math.max(1, Math.round(seg / loaded.aspect)) : seg;
    const geo = new THREE.PlaneGeometry(w, height, sx, sy);
    const pos = geo.attributes.position;
    const uv = geo.attributes.uv;
    const mat = new THREE.MeshBasicMaterial({ map: loaded.photo, toneMapped: false, transparent, depthWrite: !transparent });
    if (!loaded.depth) return { geo, mat };
    const { data, w: dw, h: dh } = loaded.depth;
    // bilinear sample of the red channel
    const at = (u: number, v: number) => {
      const x = u * (dw - 1), y = (1 - v) * (dh - 1);
      const x0 = Math.floor(x), y0 = Math.floor(y), x1 = Math.min(dw - 1, x0 + 1), y1 = Math.min(dh - 1, y0 + 1);
      const fx = x - x0, fy = y - y0;
      const p = (xx: number, yy: number) => data[(yy * dw + xx) * 4] / 255;
      return (p(x0, y0) * (1 - fx) + p(x1, y0) * fx) * (1 - fy) + (p(x0, y1) * (1 - fx) + p(x1, y1) * fx) * fy;
    };
    for (let i = 0; i < pos.count; i++) pos.setZ(i, Math.pow(at(uv.getX(i), uv.getY(i)), curve) * amount * height);
    geo.computeVertexNormals();
    return { geo, mat };
  }, [loaded, height, amount, curve, segments, transparent]);
  useEffect(() => () => {
    mesh?.geo.dispose();
    mesh?.mat.dispose();
  }, [mesh]);

  useLayoutEffect(() => {
    if (mesh && handle.id !== null) {
      advance(0); // the canvas only redraws on frame changes during a render
      continueRender(handle.id);
      handle.id = null;
    }
  }, [mesh, handle, advance]);

  if (!mesh) return null;
  return (
    <Anim position={position} rotation={rotation} scale={scale} visible={visible}>
      <mesh geometry={mesh.geo} material={mesh.mat} userData={{ shadow: false, receive: false }} />
    </Anim>
  );
};

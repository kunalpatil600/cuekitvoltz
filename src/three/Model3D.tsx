import React, { useEffect, useLayoutEffect, useMemo, useState } from 'react';
import { useThree } from '@react-three/fiber';
import { cancelRender, continueRender, delayRender, useVideoConfig } from 'remotion';
import * as THREE from 'three';
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js';
import type { GLTF } from 'three/examples/jsm/loaders/GLTFLoader.js';
import { clone as cloneSkinned } from 'three/examples/jsm/utils/SkeletonUtils.js';
import { Anim } from './Anim';
import { num, useMotion3D } from './time';
import type { N, V3M } from './time';

// A glTF / GLB model (e.g. a CC0 one from Poly Haven, Kenney or Quaternius) inside <Scene3D>. Loaded once per
// URL and cloned per instance; the render waits for it. Animation clips are sampled at the scene's
// sub-frame times, so they get the same motion blur as everything else and every frame is exact.

const cache = new Map<string, Promise<GLTF>>();
const loadGltf = (url: string) => {
  let p = cache.get(url);
  if (!p) {
    p = new GLTFLoader().loadAsync(url);
    cache.set(url, p);
  }
  return p;
};

export type Model3DProps = {
  /** URL of the .gltf / .glb (pass it through staticFile in your video) */
  src: string;
  /** scale the model so its largest side is this many units (false = keep its own size) */
  fit?: number | false;
  /** where the model's origin goes: its bottom centre (sits on the floor), its centre, or untouched */
  anchor?: 'bottom' | 'center' | 'none';
  position?: V3M;
  /** degrees, XYZ order */
  rotation?: V3M;
  scale?: N | V3M;
  visible?: N;
  /** animation clip to play: name or index (default: none) */
  clip?: string | number;
  /** clip time in seconds (default: the scene's time, so it plays at normal speed) */
  time?: N;
  /** cast and receive shadows (default true) */
  shadows?: boolean;
  /** multiplies every material's environment reflection (default 1) */
  envIntensity?: number;
  /** tweak the cloned model once it's loaded (swap materials, hide parts…) */
  onReady?: (root: THREE.Object3D, gltf: GLTF) => void;
};

export const Model3D: React.FC<Model3DProps> = ({
  src, fit = false, anchor = 'bottom', position, rotation, scale, visible, clip, time, shadows = true, envIntensity = 1, onReady,
}) => {
  const { fps } = useVideoConfig();
  const advance = useThree((s) => s.advance);
  const [gltf, setGltf] = useState<GLTF | null>(null);
  const [handle] = useState(() => ({ id: delayRender(`glTF ${src}`) as number | null }));
  useEffect(() => {
    let live = true;
    loadGltf(src).then((g) => live && setGltf(g), (e) => cancelRender(e));
    return () => {
      live = false;
    };
  }, [src]);

  const model = useMemo(() => {
    if (!gltf) return null;
    const root = cloneSkinned(gltf.scene);
    root.traverse((o) => {
      const m = o as THREE.Mesh;
      if (!m.isMesh) return;
      m.castShadow = shadows;
      m.receiveShadow = shadows;
      const mats = Array.isArray(m.material) ? m.material : [m.material];
      m.material = mats.length === 1 ? mats[0].clone() : mats.map((x) => x.clone());
      for (const x of Array.isArray(m.material) ? m.material : [m.material]) {
        if ('envMapIntensity' in x) (x as THREE.MeshStandardMaterial).envMapIntensity = envIntensity;
      }
    });
    // normalise: fit the largest side, then move the anchor to the origin
    const box = new THREE.Box3().setFromObject(root);
    const size = box.getSize(new THREE.Vector3());
    const s = fit ? fit / Math.max(size.x, size.y, size.z, 1e-6) : 1;
    root.scale.multiplyScalar(s);
    if (anchor !== 'none') {
      const c = box.getCenter(new THREE.Vector3()).multiplyScalar(s);
      root.position.set(-c.x, anchor === 'bottom' ? -box.min.y * s : -c.y, -c.z);
    }
    const holder = new THREE.Group();
    holder.add(root);
    const mixer = gltf.animations.length ? new THREE.AnimationMixer(root) : null;
    const action = (() => {
      if (!mixer || clip === undefined) return null;
      const c = typeof clip === 'number' ? gltf.animations[clip] : THREE.AnimationClip.findByName(gltf.animations, clip);
      if (!c) throw new Error(`Model3D: no clip "${clip}" in ${src} (have: ${gltf.animations.map((a) => a.name).join(', ') || 'none'})`);
      const a = mixer.clipAction(c);
      a.play();
      return a;
    })();
    onReady?.(root, gltf);
    return { holder, mixer: action ? mixer : null };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [gltf, fit, anchor, clip, shadows, envIntensity]);

  useMotion3D((t) => {
    if (model?.mixer) model.mixer.setTime(time === undefined ? t / fps : num(time, t));
  });

  useLayoutEffect(() => {
    if (model && handle.id !== null) {
      // during a render the canvas only redraws when the frame changes: redraw now that the model is in
      advance(0);
      continueRender(handle.id);
      handle.id = null;
    }
  }, [model, handle, advance]);

  if (!model) return null;
  return (
    <Anim position={position} rotation={rotation} scale={scale} visible={visible}>
      <primitive object={model.holder} />
    </Anim>
  );
};

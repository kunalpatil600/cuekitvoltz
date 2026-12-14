#pragma once
#include "scene.h"

// uploads geometry once; call per frame with the animated scene (instances, camera, time) -> linear HDR rgb (w*h*3)
struct Renderer;
Renderer* renderer_create(const Scene& S);
void renderer_frame(Renderer* R, const Scene& S, int frameSeed, std::vector<float>& rgb, std::vector<float>& depth,
                    bool denoise, void (*progress)(int, int));
void renderer_destroy(Renderer* R);

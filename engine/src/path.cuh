// The path tracer for one sample of one pixel (included after device.cuh and a `trace()` implementation).
#pragma once
// ------------------------------------------------------------------ path tracing (one sample per pixel per launch)
__device__ void render_sample(const Dev& D, int px, int py, int sample) {
    const Settings& st = D.set;
    if (px >= st.w || py >= st.h) return;
    int idx = py * st.w + px;
    Rng r{hash_u(idx * 9781u + sample * 6271u + D.frameSeed * 26699u)};
    r.next();
    float time = st.time + st.shutter * r.next();
    float tc = st.shutter > 0 ? (time - st.time) / st.shutter : 0;
    // camera
    V3 cp = lerp(D.c0.pos, D.c1.pos, tc), ct = lerp(D.c0.target, D.c1.target, tc);
    V3 fw = norm(ct - cp), rt = norm(cross(fw, v3(0, 0, 1))), up = cross(rt, fw);
    float th = tanf(D.c0.vfov * PI / 360.f), asp = (float)st.w / st.h;
    float sx = (2 * (px + r.next()) / st.w - 1) * th * asp, sy = (1 - 2 * (py + r.next()) / st.h) * th;
    V3 dir = norm(fw + rt * sx + up * sy);
    V3 org = cp;
    if (D.c0.aperture > 0) {   // thin lens
        V3 fp = cp + dir * (D.c0.focus / dot(dir, fw));
        float a = 2 * PI * r.next(), rr = D.c0.aperture * sqrtf(r.next());
        org = cp + rt * (rr * cosf(a)) + up * (rr * sinf(a));
        dir = norm(fp - org);
    }
    V3 thr = v3(1), L = v3(0);
    float lastPdf = 0; bool lastDelta = true;
    float sigt = st.fogDensity, sigs = st.fogDensity * st.fogAlbedo;
    V3 aovA = v3(0), aovN = v3(0); float aovD = 1e4f; bool aovSet = false;
    for (int depth = 0; depth < st.maxDepth; depth++) {
        Hit h;
        bool hit = trace(D, org, dir, 1e5f, time, h, false);
        float tmax = hit ? h.t : 2000.f;
        if (depth == 0) aovD = hit ? h.t : 1e4f;
        if (st.debug && depth == 0) {
            if (hit) {
                const Tri& T = D.tris[h.tri];
                Xf X = inst_xf(D.insts[h.inst], time);
                V3 n = norm(xf_v(X, cross(T.b - T.a, T.c - T.a)));
                L = st.debug == 1 ? v3(fabsf(n.x), fabsf(n.y), fabsf(n.z)) : st.debug == 2 ? D.mats[T.mat].albedo + D.mats[T.mat].emit * 0.05f : v3(10.f / (10.f + h.t));
            } else L = v3(0.2f, 0, 0.2f);
            break;
        }
        // ---- fog: equi-angular single scattering from one spot light along this segment
        if (sigt > 0 && D.nSpots > 0) {
            int si = min((int)(r.next() * D.nSpots), D.nSpots - 1);
            V3 c = spot_pos(D, si, time);
            float delta = dot(c - org, dir);
            float Dd = len(c - org - dir * delta) + 1e-3f;
            float ta = atanf((0 - delta) / Dd), tb = atanf((fminf(tmax, 600.f) - delta) / Dd);
            float tt = Dd * tanf(lerpf(ta, tb, r.next())) + delta;
            float pdf = Dd / ((tb - ta) * (Dd * Dd + (tt - delta) * (tt - delta)));
            V3 P = org + dir * tt, Ls; float dl;
            V3 I = spot_eval(D, si, time, P, Ls, dl);
            if (maxc(I) > 0 && pdf > 0) {
                Hit sh;
                if (!trace(D, P, Ls, dl - 0.05f, time, sh, true)) {
                    V3 add = thr * I * st.fogCol * (st.fogAlbedo * fog_sigma(st, P.z) * hg(dot(dir, Ls), st.fogG) * expf(-fog_tau(st, org, dir, tt) - fog_tau(st, P, Ls, dl)) * D.nSpots / pdf);
                    add = vmin(add, v3(depth > 0 ? 1.f : 3.f));
                    L += add;
                }
            }
        }
        // ---- fog: free-flight scattering event?
        if (sigt > 0) {
            float s = fog_sample(st, org, dir, r.next());
            if (s < tmax) {
                V3 P = org + dir * s;
                thr *= st.fogCol * st.fogAlbedo;
                if (maxc(st.sunCol) > 0) {   // sun in-scatter (haze glow, light shafts)
                    V3 sd = sun_dir_sample(st, r); Hit sh;
                    if (sd.z > -0.05f && !trace(D, P, sd, 1e5f, time, sh, true))
                        L += vmin(thr * st.sunCol * (hg(dot(dir, sd), st.fogG) * expf(-fog_tau(st, P, sd, 3000.f))), v3(depth > 0 ? 1.f : 4.f));
                }
                // NEE to an emissive triangle (MIS with the phase function)
                V3 lp, ln, Le; float pA; int li;
                if (sample_light(D, r, time, lp, ln, Le, pA, li) && maxc(Le) > 0) {
                    V3 d = lp - P; float dl = len(d); d = d / dl;
                    float cl = fabsf(dot(ln, d));
                    if (cl > 1e-4f) {
                        Hit sh;
                        if (!trace(D, P, d, dl - 1e-3f, time, sh, true)) {
                            float pl = pA * dl * dl / cl, ph = hg(dot(dir, d), st.fogG);
                            float w = pl * pl / (pl * pl + ph * ph);
                            V3 add = thr * Le * (ph * w * expf(-fog_tau(st, P, d, dl)) / pl);
                            L += vmin(add, v3(1.0f));
                        }
                    }
                }
                // sample the phase function (HG) for the new direction
                float g = st.fogG, u1 = r.next(), u2 = r.next();
                float sq = (1 - g * g) / (1 + g - 2 * g * u1);
                float cth = fabsf(g) < 1e-3f ? 1 - 2 * u1 : (1 + g * g - sq * sq) / (2 * g);
                float sth = sqrtf(fmaxf(0.f, 1 - cth * cth)), phi = 2 * PI * u2;
                V3 t, b; onb(dir, t, b);
                V3 nd = norm(t * (sth * cosf(phi)) + b * (sth * sinf(phi)) + dir * cth);
                lastPdf = hg(cth, g); lastDelta = false;
                org = P; dir = nd;
                if (depth >= 3) { float q = fminf(0.95f, maxc(thr)); if (r.next() > q) break; thr = thr / q; }
                continue;
            }
        }
        if (!hit) { L += thr * sky(st, dir, lastDelta); break; }
        // ---- surface
        const Instance& I = D.insts[h.inst];
        Xf X = inst_xf(I, time);
        const Tri& T = D.tris[h.tri];
        float w0 = 1 - h.u - h.v;
        V3 nloc = norm(T.na * w0 + T.nb * h.u + T.nc * h.v);
        V3 ng = norm(xf_v(X, cross(T.b - T.a, T.c - T.a)));
        V3 n = norm(xf_v(X, nloc));
        V3 P = org + dir * h.t;
        if (dot(ng, dir) > 0) { ng = -ng; n = -n; }
        if (dot(n, -dir) < 0.02f) n = ng;
        float uu = T.ua * w0 + T.ub * h.u + T.uc * h.v, vv = T.va * w0 + T.vb * h.u + T.vc * h.v;
        const Material& M = D.mats[T.mat];
        V3 tg = v3(0), bt = v3(0);
        if (M.tNrm >= 0) {
            V3 e1 = T.b - T.a, e2 = T.c - T.a;
            float du1 = T.ub - T.ua, dv1 = T.vb - T.va, du2 = T.uc - T.ua, dv2 = T.vc - T.va;
            float det = du1 * dv2 - du2 * dv1;
            if (fabsf(det) > 1e-12f) { tg = xf_v(X, (e1 * dv2 - e2 * dv1) / det); bt = xf_v(X, (e2 * du1 - e1 * du2) / det); }
        }
        Surf s = shade(D, M, (M.pattern == PAT_CARPAINT ? xf_ip(X, P) : P), n, uu, vv, time, tg, bt);
        if (M.wet > 0) {
            float pud = smooth(0.45f, 0.56f, fbm(P.x * 0.12f + 3.1f, P.y * 0.3f)) * M.wet;
            float damp = 0.5f * M.wet;
            s.albedo = s.albedo * (1.f - 0.35f * damp - 0.4f * pud);
            s.rough = lerpf(s.rough * (1.f - 0.4f * damp), 0.02f, pud); s.spec = fmaxf(s.spec, 0.8f);
            s.coat = fmaxf(s.coat, pud); s.coatRough = 0.01f;
            s.n = norm(lerp(s.n, n, pud));
        }
        if (dot(s.n, -dir) < 0.02f) s.n = n;
        s.cn = n;
        if (!aovSet && s.glass == 0 && !(s.rough < 0.05f && s.metal > 0.5f)) {
            aovA = vmin(s.albedo + s.emit * 0.1f, v3(1.f)); aovN = s.n; aovSet = true;
        }
        // emission (MIS against light sampling)
        if (maxc(s.emit) > 0) {
            float w = 1;
            if (!lastDelta) {
                float pA = light_pdfA(D, h.tri, h.inst, time);
                float pl = pA * h.t * h.t / fmaxf(fabsf(dot(ng, dir)), 1e-4f);
                w = lastPdf * lastPdf / (lastPdf * lastPdf + pl * pl);
            }
            V3 add = thr * s.emit * w;
            if (depth > 1) add = vmin(add, v3(6.f));
            L += add;
        }
        V3 wo = -dir;
        P = P + ng * 1e-3f;
        // thin glass: reflect (Fresnel) or pass straight through, tinted
        if (s.glass > 0) {
            float c = fabsf(dot(n, wo));
            float F = 0.04f + 0.96f * powf(1 - c, 5.f);
            if (r.next() < F) { dir = norm(dir - n * (2 * dot(dir, n))); org = P; }
            else { thr *= s.albedo; org = org + dir * (h.t + 2e-3f); }
            lastDelta = true;
            continue;
        }
        Lobes Lb = lobes(s);
        // NEE: one emissive triangle (MIS)
        {
            V3 lp, ln, Le; float pA; int li;
            if (sample_light(D, r, time, lp, ln, Le, pA, li) && maxc(Le) > 0) {
                V3 d = lp - P; float dl = len(d); d = d / dl;
                float cl = fabsf(dot(ln, d));
                V3 f; float pb;
                bsdf_eval(s, Lb, s.n, wo, d, f, pb);
                if (cl > 1e-4f && maxc(f) > 0) {
                    Hit sh;
                    if (!trace(D, P, d, dl - 2e-3f, time, sh, true)) {
                        float pl = pA * dl * dl / cl;
                        float w = pl * pl / (pl * pl + pb * pb);
                        V3 add = thr * f * Le * (dot(s.n, d) * w * expf(-fog_tau(st, P, d, dl)) / pl);
                        if (depth > 0) add = vmin(add, v3(4.f));
                        L += add;
                    }
                }
            }
        }
        // NEE: one spot light (delta)
        if (D.nSpots > 0) {
            int si = min((int)(r.next() * D.nSpots), D.nSpots - 1);
            V3 Ls; float dl;
            V3 Ii = spot_eval(D, si, time, P, Ls, dl);
            if (maxc(Ii) > 0) {
                V3 f; float pb;
                bsdf_eval(s, Lb, s.n, wo, Ls, f, pb);
                if (maxc(f) > 0) {
                    Hit sh;
                    if (!trace(D, P, Ls, dl - 0.02f, time, sh, true)) {
                        V3 add = thr * f * Ii * (dot(s.n, Ls) * expf(-fog_tau(st, P, Ls, dl)) * D.nSpots);
                        if (depth > 0) add = vmin(add, v3(4.f));
                        L += add;
                    }
                }
            }
        }
        // NEE: the sun (small disk, treated as delta: BSDF rays do not add the disk)
        if (maxc(st.sunCol) > 0) {
            V3 sd = sun_dir_sample(st, r);
            V3 f; float pb;
            bsdf_eval(s, Lb, s.n, wo, sd, f, pb);
            if (maxc(f) > 0 && dot(sd, ng) > 0) {
                Hit sh;
                if (!trace(D, P, sd, 1e5f, time, sh, true)) {
                    V3 add = thr * f * st.sunCol * (dot(s.n, sd) * expf(-fog_tau(st, P, sd, 3000.f)));
                    if (depth > 0) add = vmin(add, v3(4.f));
                    L += add;
                }
            }
        }
        // sample the BSDF
        float x = r.next();
        V3 wi;
        if (x < Lb.pd) {
            float u1 = r.next(), u2 = r.next(), rr = sqrtf(u1), ph = 2 * PI * u2;
            V3 t, b; onb(s.n, t, b);
            wi = norm(t * (rr * cosf(ph)) + b * (rr * sinf(ph)) + s.n * sqrtf(fmaxf(0.f, 1 - u1)));
        } else {
            bool coatLobe = x >= Lb.pd + Lb.ps;
            V3 hh = ggx_h(coatLobe ? s.cn : s.n, coatLobe ? Lb.ac : Lb.as, r.next(), r.next());
            wi = norm(dir - hh * (2 * dot(dir, hh)));
        }
        V3 f; float pb;
        bsdf_eval(s, Lb, s.n, wo, wi, f, pb);
        if (pb <= 1e-6f || maxc(f) <= 0 || dot(wi, ng) <= 0) break;
        thr *= f * (dot(s.n, wi) / pb);
        lastPdf = pb; lastDelta = false;
        org = P; dir = wi;
        if (depth >= 2) { float q = fminf(0.95f, maxc(thr)); if (r.next() > q) break; thr = thr / q; }
    }
    if (!(L.x == L.x && L.y == L.y && L.z == L.z)) L = v3(0);
    float3& A = D.accum[idx];
    A.x += L.x; A.y += L.y; A.z += L.z;
    if (sample == 0) {
        D.alb[idx] = make_float3(aovA.x, aovA.y, aovA.z);
        D.nrm[idx] = make_float3(aovN.x, aovN.y, aovN.z);
        D.dep[idx] = aovD;
    } else {
        float k = 1.f / (sample + 1);
        float3& a = D.alb[idx]; a.x += (aovA.x - a.x) * k; a.y += (aovA.y - a.y) * k; a.z += (aovA.z - a.z) * k;
        float3& nn = D.nrm[idx]; nn.x += (aovN.x - nn.x) * k; nn.y += (aovN.y - nn.y) * k; nn.z += (aovN.z - nn.z) * k;
    }
}

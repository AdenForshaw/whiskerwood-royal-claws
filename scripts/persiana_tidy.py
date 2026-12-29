"""Tidy pass on Lady Persiana's clipper, run by persiana_figurehead.py after the figurehead is fitted.

  - see-through gaps: the source model left some hull and yard faces wound inwards, so the game culls them and you see through the
    ship. Faces seen only (or mostly) from behind, from outside, are turned round; faces seen from both sides get a
    matching back face, as on her sails. A back face is the same triangle wound the other way, so only one of the two is
    ever drawn and nothing can flicker.
  - gold stripe: her stripe is painted on a 1K map, so its edges step and smear. A gilded moulding is laid over it,
    following the hull's skin, 1.6 cm taller than the paint so the painted edges are covered. No map changes.
  - bow rail: the cream rail cap round the bow is lumpy and faceted. A clean cap is laid over it, following the bow's
    outline in plan and a smooth sheer, from where the forecastle rail starts to the stem.
Nothing else is changed. Uses only numpy.
"""

from __future__ import annotations

import math

import numpy as np

UV_GOLD = (0.6276, 0.7337)
UV_CREAM_PROBE = None  # set by measure(): a uv inside her cream rail paint


# --- mesh access and a parallel-ray caster ------------------------------------------------------------------------

def parse(L: list, groups=("RCShipHull",)):
    V = np.array([list(map(float, l.split()[1:4])) for l in L if l.startswith("v ")])
    VT = np.array([list(map(float, l.split()[1:3])) for l in L if l.startswith("vt ")])
    VN = np.array([list(map(float, l.split()[1:4])) for l in L if l.startswith("vn ")])
    cur = None; F = []; FT = []; FN = []; LN = []
    for i, l in enumerate(L):
        if l.startswith("usemtl"):
            cur = l.split()[1]
        if l.startswith("f ") and cur in groups:
            q = [x.split("/") for x in l.split()[1:]]
            if len(q) != 3:
                raise SystemExit("expected triangles")
            F.append([int(x[0]) - 1 for x in q]); FT.append([int(x[1]) - 1 for x in q])
            FN.append([int(x[2]) - 1 for x in q]); LN.append(i)
    return V, VT, VN, np.array(F), np.array(FT), np.array(FN), np.array(LN)


def basis(D):
    D = np.asarray(D, float); D = D / np.linalg.norm(D)
    a = np.array([0, 0, 1.0]) if abs(D[2]) < 0.9 else np.array([1.0, 0, 0])
    r = np.cross(a, D); r /= np.linalg.norm(r)
    return D, r, np.cross(D, r)


def first_hits(V, F, D, pts2=None, spacing=2.0, tile=24):
    """Parallel rays along D. Returns ray coords, face hit (-1 for none), barycentrics, depth along D."""
    D, r, u = basis(D)
    P2 = np.stack([V @ r, V @ u], 1); dep = V @ D
    T2 = P2[F]; Td = dep[F]; lo = T2.min(1); hi = T2.max(1)
    if pts2 is None:
        gx = np.arange(lo[:, 0].min(), hi[:, 0].max(), spacing); gy = np.arange(lo[:, 1].min(), hi[:, 1].max(), spacing)
        X, Y = np.meshgrid(gx, gy); pts2 = np.stack([X.ravel(), Y.ravel()], 1)
    R = len(pts2); face = np.full(R, -1); W = np.zeros((R, 3)); best = np.full(R, np.inf)
    key = np.floor(pts2 / (spacing * tile)).astype(int)
    order = np.lexsort((key[:, 1], key[:, 0])); ks = key[order]
    brk = np.flatnonzero(np.any(np.diff(ks, axis=0) != 0, axis=1)) + 1
    a, b, c = T2[:, 0], T2[:, 1], T2[:, 2]
    den = (b[:, 1] - c[:, 1]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 1] - c[:, 1])
    okd = np.abs(den) > 1e-12
    for grp in np.split(order, brk):
        p = pts2[grp]; plo = p.min(0); phi = p.max(0)
        sel = np.flatnonzero(okd & (hi[:, 0] >= plo[0]) & (lo[:, 0] <= phi[0]) & (hi[:, 1] >= plo[1]) & (lo[:, 1] <= phi[1]))
        for s in range(0, len(sel), 4000):
            ss = sel[s:s + 4000]
            A, B, C, dn = a[ss], b[ss], c[ss], den[ss]
            px = p[:, None, 0]; py = p[:, None, 1]
            w0 = ((B[:, 1] - C[:, 1]) * (px - C[:, 0]) + (C[:, 0] - B[:, 0]) * (py - C[:, 1])) / dn
            w1 = ((C[:, 1] - A[:, 1]) * (px - C[:, 0]) + (A[:, 0] - C[:, 0]) * (py - C[:, 1])) / dn
            w2 = 1 - w0 - w1
            m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            d = np.where(m, w0 * Td[ss, 0] + w1 * Td[ss, 1] + w2 * Td[ss, 2], np.inf)
            k = d.argmin(1); ar = np.arange(len(k)); dk = d[ar, k]
            upd = dk < best[grp]; gi = grp[upd]
            best[gi] = dk[upd]; face[gi] = ss[k[upd]]
            W[gi] = np.stack([w0[ar, k], w1[ar, k], w2[ar, k]], 1)[upd]
    return pts2, face, W, best


def views(elevations=(0, 12, 30, 50, 70)):
    out = []
    for el in elevations:
        for az in range(0, 360, 45 if el < 70 else 90):
            e, z = math.radians(el), math.radians(az)
            out.append(-np.array([math.cos(e) * math.cos(z), math.cos(e) * math.sin(z), math.sin(e)]))
    out.append(np.array([0, 0, -1.0]))
    return out


def at_points(V, F, D, P3):
    """First hit of rays along D through world points P3 (the rays start far behind them)."""
    Dn, r, u = basis(D)
    _, f, W, dep = first_hits(V, F, Dn, pts2=np.stack([P3 @ r, P3 @ u], 1))
    hitp = (V[F[np.maximum(f, 0)]] * W[..., None]).sum(1)
    return f, W, hitp


# --- see-through gaps ---------------------------------------------------------------------------------------------

def gap_faces(L: list):
    """Faces (hull and sails) that are the nearest surface on some ray from outside but face away from it, and are not covered by
    a coplanar front face (a back face we already added)."""
    V, VT, VN, F, FT, FN, LN = parse(L, ("RCShipHull", "RCShipSails"))
    N = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    front_n = np.zeros(len(F), int); back_n = np.zeros(len(F), int); gap_n = np.zeros(len(F), int)
    for D in views():
        p, f, W, d2 = first_hits(V, F, D)
        Dn = basis(D)[0]
        h = f >= 0; back = np.zeros(len(f), bool); back[h] = (N[f[h]] @ Dn) > 0
        np.add.at(back_n, f[h & back], 1); np.add.at(front_n, f[h & ~back], 1)
        fr = np.flatnonzero((N @ Dn) < 0)
        _, f1, _, d1 = first_hits(V, F[fr], D, pts2=p[h & back])
        g = (f1 < 0) | (d1 > d2[h & back] + 2.5)  # a face just behind (a moulding on the skin) is no gap
        np.add.at(gap_n, f[h & back][g], 1)
    return V, VN, F, FN, LN, front_n, back_n, gap_n


def close_gaps(L: list, passes: int = 3):
    """Turns round faces seen only from behind; gives the rest a matching back face. Returns new lines and counts."""
    flipped = added = 0
    for _ in range(passes):
        V, VN, F, FN, LN, fr, bk, gp = gap_faces(L)
        need = gp > 0
        if not need.any():
            break
        flip = need & (fr == 0)
        dup = need & ~flip
        nvn = len(VN); new_vn = []

        def neg(i):
            new_vn.append(-VN[i]); return nvn + len(new_vn)

        lines = list(L)
        for i in np.flatnonzero(flip):
            q = [x.split("/") for x in L[LN[i]].split()[1:]]
            lines[LN[i]] = "f " + " ".join(f"{a}/{b}/{neg(int(c) - 1)}" for a, b, c in (q[0], q[2], q[1]))
        sails_at = next(i for i, l in enumerate(L) if l.startswith("usemtl RCShipSails"))
        backs, sail_backs = [], []
        for i in np.flatnonzero(dup):
            q = [x.split("/") for x in L[LN[i]].split()[1:]]
            (sail_backs if LN[i] > sails_at else backs).append(
                "f " + " ".join(f"{a}/{b}/{neg(int(c) - 1)}" for a, b, c in (q[0], q[2], q[1])))
        last = max(i for i, l in enumerate(lines) if l.startswith("vn "))
        lines = lines[:last + 1] + [f"vn {n[0]:.4f} {n[1]:.4f} {n[2]:.4f}" for n in new_vn] + lines[last + 1:]
        s = next(i for i, l in enumerate(lines) if l.startswith("usemtl RCShipSails"))
        L = lines[:s] + backs + lines[s:] + sail_backs
        flipped += int(flip.sum()); added += int(dup.sum())
    return L, flipped, added


# --- the gold stripe ----------------------------------------------------------------------------------------------

def gold_mask(col):
    return (col[:, 0] > 170) & (col[:, 0] - col[:, 2] > 60) & (col[:, 1] > 120)


def sample(T, VT, FT, f, W):
    uv = (VT[FT[np.maximum(f, 0)]] * W[..., None]).sum(1); H, Wd = T.shape[:2]
    return T[((1 - uv[:, 1] % 1) * (H - 1)).astype(int), ((uv[:, 0] % 1) * (Wd - 1)).astype(int)]


def smooth(y, k=9):
    y = np.asarray(y, float); pad = np.pad(y, k // 2, mode="edge")
    return np.convolve(pad, np.ones(k) / k, mode="valid")


def stripe(add, L: list, T) -> dict:
    """Measures the painted stripe on each side and lays a gilded moulding over it."""
    V, VT, VN, F, FT, FN, LN = parse(L)
    xs = np.arange(-470.0, 330.0, 4.0); zs = np.arange(86.0, 128.0, 0.5)
    X, Z = np.meshgrid(xs, zs); info = {}
    for sg in (1, -1):
        D = np.array([0, -sg, 0.0])
        P3 = np.stack([X.ravel(), np.zeros(X.size), Z.ravel()], 1)
        f, W, hp = at_points(V, F, D, P3)
        G = (gold_mask(sample(T, VT, FT, f, W)) & (f >= 0)).reshape(X.shape)
        top, bot, ok = [], [], []
        for j in range(len(xs)):
            g = G[:, j]
            if g.sum() < 10:
                top.append(np.nan); bot.append(np.nan); ok.append(False); continue
            # the run of gold nearest z 103 (the stripe), ignoring the waist rail's gilding higher up
            idx = np.flatnonzero(g); k0 = idx[np.argmin(np.abs(zs[idx] - 103.0))]
            a = b = k0
            while a > 0 and G[a - 1, j]: a -= 1
            while b < len(zs) - 1 and G[b + 1, j]: b += 1
            bot.append(zs[a]); top.append(zs[b]); ok.append(True)
        ok = np.array(ok); top = np.array(top); bot = np.array(bot)
        jx = np.flatnonzero(ok); x0, x1 = xs[jx[0]], xs[jx[-1]]
        # straight edges: a smooth low-order fit, not the stepped paint
        pt = np.polyfit(xs[ok], top[ok], 4); pb = np.polyfit(xs[ok], bot[ok], 4)
        x_end = max(x1 + 4.0, 314.0)  # both sides end level, just past the old wale's tip (paint ends at x 306-310)
        xx = np.concatenate([np.arange(x0 + 1, 150.0, 6.0), np.arange(150.0, x_end, 3.0), [x_end]])
        rows = 3
        info[sg] = (float(x0), float(x_end))
        zt = np.polyval(pt, xx) + 1.2; zb = np.polyval(pb, xx) - 1.2
        Zr = np.stack([zb + (zt - zb) * k / (rows - 1) for k in range(rows)], 1)  # (n, rows)
        P3 = np.stack([np.repeat(xx, rows), np.zeros(Zr.size), Zr.ravel()], 1)
        f, W, hp = at_points(V, F, D, P3)
        ys = np.abs(hp[:, 1]).reshape(Zr.shape)
        ys = np.where((f >= 0).reshape(Zr.shape), ys, np.nan)
        for k in range(rows):
            col = ys[:, k]; good = ~np.isnan(col)
            ys[:, k] = smooth(np.interp(xx, xx[good], col[good]), 3)
        # a flat face standing proud of the stripe's highest point, so the old wale never shows through it
        # (measured on a finer grid too, so a bulge between the rows cannot poke through)
        Zf = np.stack([zb + (zt - zb) * k / 8 for k in range(9)], 1)
        ff, _, hf = at_points(V, F, D, np.stack([np.repeat(xx, 9), np.zeros(Zf.size), Zf.ravel()], 1))
        yf = np.where((ff >= 0).reshape(Zf.shape), np.abs(hf[:, 1]).reshape(Zf.shape), np.nan)
        peak = np.nanmax(np.concatenate([yf, ys], 1), 1)
        peak = np.maximum.reduce([peak, np.r_[peak[:1], peak[:-1]], np.r_[peak[1:], peak[-1:]]])  # and between samples
        face = peak[:, None] + 1.0
        out = sg * np.repeat(face, rows, 1); inn = sg * (ys - 0.6)
        n = len(xx)
        Pt = lambda i, k, yy: (xx[i], yy[i, k], Zr[i, k])  # noqa: E731
        for i in range(n - 1):
            for k in range(rows - 1):
                add.poly([Pt(i, k, out), Pt(i + 1, k, out), Pt(i + 1, k + 1, out), Pt(i, k + 1, out)], UV_GOLD,
                         (0, sg, 0))
            add.poly([Pt(i, rows - 1, out), Pt(i + 1, rows - 1, out), Pt(i + 1, rows - 1, inn), Pt(i, rows - 1, inn)],
                     UV_GOLD, (0, 0, 1))
            add.poly([Pt(i, 0, out), Pt(i + 1, 0, out), Pt(i + 1, 0, inn), Pt(i, 0, inn)], UV_GOLD, (0, 0, -1))
        for i, h in ((0, (-1, 0, 0)), (n - 1, (1, 0, 0))):
            for k in range(rows - 1):
                add.poly([Pt(i, k, out), Pt(i, k + 1, out), Pt(i, k + 1, inn), Pt(i, k, inn)], UV_GOLD, h)
    return info


# --- the bow rail cap ---------------------------------------------------------------------------------------------

def cream_mask(col):
    return (col.mean(1) > 170) & (col[:, 0] - col[:, 2] < 70)


def rail_cap(add, L: list, T, uv_cream) -> dict:
    """A clean cream cap over the forecastle rail, from x 178 round the bow to the stem."""
    V, VT, VN, F, FT, FN, LN = parse(L)
    P = V[F]; ext = P.max(1) - P.min(1); c = P.mean(1)
    keep = (P[:, :, 2].max(1) < 200) & (ext[:, 0] < 45) & ~((np.abs(c[:, 1]) < 10) & (c[:, 0] > 300) & (c[:, 2] > 168))
    F2, FT2 = F[keep], FT[keep]
    xs = np.arange(176.0, 332.0, 2.0); ys = np.arange(0.0, 100.0, 0.5)
    X, Y = np.meshgrid(xs, ys)
    ymax = np.full(len(xs), np.nan); ztop = np.full(len(xs), np.nan)
    for sg in (1, -1):
        P3 = np.stack([X.ravel(), sg * Y.ravel(), np.full(X.size, 300.0)], 1)
        f, W, hp = at_points(V, F2, np.array([0, 0, -1.0]), P3)
        hit = (f >= 0).reshape(X.shape); cr = (cream_mask(sample(T, VT, FT2, f, W)) & (f >= 0)).reshape(X.shape)
        zz = hp[:, 2].reshape(X.shape)
        for j in range(len(xs)):
            hy = ys[hit[:, j] & (zz[:, j] > 120)]
            if len(hy):
                ymax[j] = np.nanmax([ymax[j], hy.max()])
            band = cr[:, j] & (Y[:, j] > (hy.max() - 20 if len(hy) else 0))
            if band.any():
                ztop[j] = np.nanmax([ztop[j], zz[band, j].max()])
    good = ~np.isnan(ymax)
    yo = smooth(np.interp(xs, xs[good], ymax[good]), 7) + 0.6
    yo = np.minimum.accumulate(yo)  # the bow only narrows going forward
    g2 = ~np.isnan(ztop)
    zt = np.interp(xs, xs[g2], ztop[g2])
    # running upper envelope, then a smooth sheer through it, so no lump pokes through the cap
    env = np.array([zt[max(0, j - 4):j + 5].max() for j in range(len(zt))])
    zfit = np.polyval(np.polyfit(xs, env, 2), xs)
    zcap = np.maximum(zfit, env) ; zcap = smooth(zcap, 9) + 0.8
    zcap = np.maximum(zcap, env + 0.4)
    width = 18.0; skirt = 8.0
    # plan outline: outer edge points and inward normals
    pts = np.stack([xs, yo], 1)
    tang = np.gradient(pts, axis=0); tang /= np.linalg.norm(tang, axis=1)[:, None]
    nin = np.stack([tang[:, 1], -tang[:, 0]], 1)
    nin *= np.sign(-nin[:, 1:2] + 1e-9)  # pointing towards the centreline
    inner = pts + nin * width
    inner[:, 1] = np.maximum(inner[:, 1], 0.0)
    keepi = inner[:, 0] <= xs[-1]
    inner[~keepi, 0] = pts[~keepi, 0]
    for sg in (1, -1):
        O = [(p[0], sg * p[1]) for p in pts]; I = [(p[0], sg * p[1]) for p in inner]
        for i in range(len(xs) - 1):
            zt0, zt1 = zcap[i], zcap[i + 1]
            o0 = (O[i][0], O[i][1], zt0); o1 = (O[i + 1][0], O[i + 1][1], zt1)
            i0 = (I[i][0], I[i][1], zt0); i1 = (I[i + 1][0], I[i + 1][1], zt1)
            add.poly([o0, o1, i1, i0], uv_cream, (0, 0, 1))
            add.poly([o0, o1, (o1[0], o1[1], zt1 - skirt), (o0[0], o0[1], zt0 - skirt)], uv_cream, (0, sg, 0.0))
            add.poly([i0, i1, (i1[0], i1[1], zt1 - 5.0), (i0[0], i0[1], zt0 - 5.0)], uv_cream, (0, -sg, 0.0))
        # aft end of the cap
        add.poly([(O[0][0], O[0][1], zcap[0]), (I[0][0], I[0][1], zcap[0]), (I[0][0], I[0][1], zcap[0] - 5.0),
                  (O[0][0], O[0][1], zcap[0] - skirt)], uv_cream, (-1, 0, 0))
    # the nose, where the two sides meet at the stem
    tip = (xs[-1] + 1.0, 0.0, zcap[-1])
    for sg in (1, -1):
        add.poly([(xs[-1], sg * yo[-1], zcap[-1]), tip, (xs[-1], sg * inner[-1, 1], zcap[-1])], uv_cream, (0, 0, 1))
        add.poly([(xs[-1], sg * yo[-1], zcap[-1]), (xs[-1], sg * yo[-1], zcap[-1] - skirt),
                  (tip[0], 0.0, zcap[-1] - skirt), tip], uv_cream, (1, sg, 0))
    return {"x": (xs[0], xs[-1]), "z": (round(float(zcap.min()), 1), round(float(zcap.max()), 1))}


def find_uv(L: list, T, mask_fn, near) -> tuple:
    """A uv inside a paint colour: the texel-centre uv of the matching face closest to `near`."""
    V, VT, VN, F, FT, FN, LN = parse(L)
    c = V[F].mean(1); uv = VT[FT].mean(1); H, W = T.shape[:2]
    col = T[((1 - uv[:, 1] % 1) * (H - 1)).astype(int), ((uv[:, 0] % 1) * (W - 1)).astype(int)]
    m = mask_fn(col)
    # pick a face whose three corners all sample the colour, so the uv is well inside the paint
    corners = VT[FT]
    cc = np.stack([T[((1 - corners[:, k, 1] % 1) * (H - 1)).astype(int), ((corners[:, k, 0] % 1) * (W - 1)).astype(int)]
                   for k in range(3)], 1)
    m &= mask_fn(cc[:, 0]) & mask_fn(cc[:, 1]) & mask_fn(cc[:, 2])
    i = np.flatnonzero(m)[np.argmin(np.linalg.norm(c[m] - np.asarray(near), axis=1))]
    return tuple(round(float(v), 4) for v in uv[i])

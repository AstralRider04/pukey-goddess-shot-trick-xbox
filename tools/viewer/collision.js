// Walking with collision against the scene file's triangles (COLL), as the console title does it (keep the two alike:
// title/src/walker.cpp).
// The player is a column: feet on the ground, eyes EYE above them. The ground is the highest triangle under the feet
// within a step up (or the fall); walls push the body out sideways, tested as three spheres from above a step to the
// head, so steps and stairs do not block.
export const EYE = 1.86, RADIUS = 0.3, STEP = 0.4, GRAVITY = 9.8, CELL = 0.5;
const BODY = [0.55, 1.1, 1.65];  // sphere centres above the feet

export class Walker {
  constructor(triangles) {  // Float32Array, 9 floats a triangle
    this.tri = triangles;
    this.count = triangles.length / 9;
    let lo = [Infinity, Infinity], hi = [-Infinity, -Infinity];
    for (let i = 0; i < this.count; i++)
      for (let k = 0; k < 3; k++) {
        const x = triangles[i * 9 + k * 3], z = triangles[i * 9 + k * 3 + 2];
        lo = [Math.min(lo[0], x), Math.min(lo[1], z)]; hi = [Math.max(hi[0], x), Math.max(hi[1], z)];
      }
    this.origin = lo;
    this.nx = Math.ceil((hi[0] - lo[0]) / CELL) + 1; this.nz = Math.ceil((hi[1] - lo[1]) / CELL) + 1;
    const cells = Array.from({ length: this.nx * this.nz }, () => []);
    for (let i = 0; i < this.count; i++) {
      const t = triangles.subarray(i * 9, i * 9 + 9);
      const x0 = Math.min(t[0], t[3], t[6]), x1 = Math.max(t[0], t[3], t[6]);
      const z0 = Math.min(t[2], t[5], t[8]), z1 = Math.max(t[2], t[5], t[8]);
      for (let cx = this.cellX(x0); cx <= this.cellX(x1); cx++)
        for (let cz = this.cellZ(z0); cz <= this.cellZ(z1); cz++) cells[cz * this.nx + cx].push(i);
    }
    this.cells = cells;
    this.feet = [0, 0, 0]; this.fall = 0; this.mark = new Uint32Array(this.count); this.stamp = 0;
  }
  cellX(x) { return Math.max(0, Math.min(this.nx - 1, Math.floor((x - this.origin[0]) / CELL))); }
  cellZ(z) { return Math.max(0, Math.min(this.nz - 1, Math.floor((z - this.origin[1]) / CELL))); }
  near(x, z, reach, visit) {  // each triangle in the cells within reach, once
    this.stamp++;
    for (let cx = this.cellX(x - reach); cx <= this.cellX(x + reach); cx++)
      for (let cz = this.cellZ(z - reach); cz <= this.cellZ(z + reach); cz++)
        for (const i of this.cells[cz * this.nx + cx])
          if (this.mark[i] !== this.stamp) { this.mark[i] = this.stamp; visit(i); }
  }
  // The highest point of the triangles under (x, z) below the height top, or -Infinity.
  ground(x, z, top) {
    let best = -Infinity;
    this.near(x, z, 0, (i) => {
      const t = this.tri, o = i * 9;
      const ax = t[o], ay = t[o + 1], az = t[o + 2], bx = t[o + 3], by = t[o + 4], bz = t[o + 5], cx = t[o + 6], cy = t[o + 7], cz = t[o + 8];
      const d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
      if (Math.abs(d) < 1e-9) return;
      const u = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d, v = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d, w = 1 - u - v;
      if (u < -1e-4 || v < -1e-4 || w < -1e-4) return;
      const y = u * ay + v * by + w * cy;
      if (y <= top && y > best) best = y;
    });
    return best;
  }
  place(eye) { this.feet = [eye[0], eye[1] - EYE, eye[2]]; this.fall = 0; this.settle(1.0); }
  eye() { return [this.feet[0], this.feet[1] + EYE, this.feet[2]]; }
  settle(dt) {
    const f = this.feet;
    // The ground under the feet's centre and around them (a column, not a point: the edge of a step holds you).
    let g = -Infinity;
    for (const [dx, dz] of [[0, 0], [RADIUS * 0.6, 0], [-RADIUS * 0.6, 0], [0, RADIUS * 0.6], [0, -RADIUS * 0.6]])
      g = Math.max(g, this.ground(f[0] + dx, f[2] + dz, f[1] + STEP));
    if (g >= f[1] - 0.05) { f[1] = g; this.fall = 0; }               // on the ground, or stepped up onto it
    else if (g > f[1] - STEP && this.fall === 0) { f[1] = g; }        // walking down a step
    else { this.fall += GRAVITY * dt; f[1] = Math.max(f[1] - this.fall * dt, g); if (f[1] === g) this.fall = 0; }
  }
  push() {  // the body's spheres out of the walls, sideways
    const f = this.feet, t = this.tri;
    for (let round = 0; round < 3; round++)
      for (const h of BODY) {
        const c = [f[0], f[1] + h, f[2]];
        this.near(c[0], c[2], RADIUS, (i) => {
          const q = closest(c, t, i * 9);
          let dx = c[0] - q[0], dy = c[1] - q[1], dz = c[2] - q[2];
          const d2 = dx * dx + dy * dy + dz * dz;
          if (d2 >= RADIUS * RADIUS || d2 < 1e-12) return;
          const d = Math.sqrt(d2), side = Math.hypot(dx, dz);
          if (side / d < 0.3) return;  // a floor or ceiling, not a wall
          const depth = RADIUS - d;
          f[0] += dx / side * depth; f[2] += dz / side * depth; c[0] = f[0]; c[2] = f[2];
        });
      }
  }
  move(dx, dz, dt) {  // a step of walking, split so a fast step cannot pass through a thin wall
    const steps = Math.max(1, Math.ceil(Math.hypot(dx, dz) / (RADIUS * 0.5)));
    for (let s = 0; s < steps; s++) {
      this.feet[0] += dx / steps; this.feet[2] += dz / steps;
      this.push(); this.settle(dt / steps);
    }
  }
}

// The point of triangle t (at offset o) closest to p (Ericson, Real-Time Collision Detection, 5.1.5).
function closest(p, t, o) {
  const a = [t[o], t[o + 1], t[o + 2]], b = [t[o + 3], t[o + 4], t[o + 5]], c = [t[o + 6], t[o + 7], t[o + 8]];
  const sub = (u, v) => [u[0] - v[0], u[1] - v[1], u[2] - v[2]], dot = (u, v) => u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
  const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
  const d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return a;
  const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return b;
  const vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) { const v = d1 / (d1 - d3); return [a[0] + v * ab[0], a[1] + v * ab[1], a[2] + v * ab[2]]; }
  const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return c;
  const vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) { const w = d2 / (d2 - d6); return [a[0] + w * ac[0], a[1] + w * ac[1], a[2] + w * ac[2]]; }
  const va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
    const w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
    return [b[0] + w * (c[0] - b[0]), b[1] + w * (c[1] - b[1]), b[2] + w * (c[2] - b[2])];
  }
  const denom = 1 / (va + vb + vc), v = vb * denom, w = vc * denom;
  return [a[0] + ab[0] * v + ac[0] * w, a[1] + ab[1] * v + ac[1] * w, a[2] + ab[2] * v + ac[2] * w];
}

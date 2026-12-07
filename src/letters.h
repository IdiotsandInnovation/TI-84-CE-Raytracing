#pragma once

/* 3D block letters spelling "UR PP", standing on the floor in front of the
 * left sphere. Each letter is built from a few axis-aligned boxes (strokes)
 * extruded toward the back of the room; the R's diagonal leg is a short
 * staircase of boxes.
 *
 * All boxes are enclosed in one bounding box which is tested first, so rays
 * that miss the letters only cost a single box test.
 */

#include "fixedpoint.h"
#include "vector.h"
#include "ray.h"

struct Box {
  Vec3 lo;
  Vec3 hi;
};

// Letter dimensions (world units)
#define LETTER_H 0.30f   // height
#define LETTER_W 0.18f   // width
#define LETTER_S 0.055f  // stroke thickness
#define LETTER_GAP 0.045f // space between letters
#define WORD_GAP 0.12f   // extra space between "UR" and "PP"

// Placement: left edge, floor height, and front face / depth along z
#define LETTERS_X0 -0.865f
#define LETTERS_Y0 -1.0f
#define LETTERS_Z0 2.25f
#define LETTERS_DEPTH 0.18f

// Middle bar height of R and P, as a fraction of the letter height
#define BAR_Y 0.45f

#define NUM_LETTER_BOXES 18

/* Builds a stroke for a letter whose left edge is at x0, from 2D letter-local
 * coordinates (x in [0, LETTER_W], y in [0, LETTER_H])
 */
Box stroke(float x0, float sx0, float sy0, float sx1, float sy1) {
  Box b;
  b.lo = Vec3(LETTERS_X0 + x0 + sx0, LETTERS_Y0 + sy0, LETTERS_Z0);
  b.hi = Vec3(LETTERS_X0 + x0 + sx1, LETTERS_Y0 + sy1, LETTERS_Z0 + LETTERS_DEPTH);
  return b;
}

// Left edges of each letter
#define U_X  0.0f
#define R_X  (U_X + LETTER_W + LETTER_GAP)
#define P1_X (R_X + LETTER_W + LETTER_GAP + WORD_GAP)
#define P2_X (P1_X + LETTER_W + LETTER_GAP)

#define W LETTER_W
#define H LETTER_H
#define S LETTER_S
#define BAR (BAR_Y * LETTER_H)
#define STEP (BAR / 3)

Box letter_boxes[NUM_LETTER_BOXES] = {
  // U: two uprights and a bottom bar
  stroke(U_X, 0,     0, S, H),
  stroke(U_X, W - S, 0, W, H),
  stroke(U_X, 0,     0, W, S),

  // R: upright, top bar, middle bar, upper right side, and a stepped leg
  stroke(R_X, 0,     0,       S, H),
  stroke(R_X, 0,     H - S,   W, H),
  stroke(R_X, 0,     BAR,     W, BAR + S),
  stroke(R_X, W - S, BAR,     W, H),
  stroke(R_X, 0.36f * W,           2 * STEP, 0.36f * W + 1.3f * S, BAR),
  stroke(R_X, 0.55f * W,           STEP,     0.55f * W + 1.3f * S, 2 * STEP),
  stroke(R_X, W - 1.3f * S,        0,        W,                    STEP),

  // P: upright, top bar, middle bar, upper right side
  stroke(P1_X, 0,     0,     S, H),
  stroke(P1_X, 0,     H - S, W, H),
  stroke(P1_X, 0,     BAR,   W, BAR + S),
  stroke(P1_X, W - S, BAR,   W, H),

  // P
  stroke(P2_X, 0,     0,     S, H),
  stroke(P2_X, 0,     H - S, W, H),
  stroke(P2_X, 0,     BAR,   W, BAR + S),
  stroke(P2_X, W - S, BAR,   W, H),
};

#undef W
#undef H
#undef S
#undef BAR
#undef STEP

struct Letters {
  Box* boxes;
  uint8_t count;
  Box bounds;
  bool reflective;

  Letters(Box* _boxes, uint8_t _count, bool _reflective) {
    boxes = _boxes;
    count = _count;
    reflective = _reflective;

    bounds = boxes[0];
    for (uint8_t i = 1; i < count; i++) {
      Box& b = boxes[i];
      if (b.lo.x < bounds.lo.x) bounds.lo.x = b.lo.x;
      if (b.lo.y < bounds.lo.y) bounds.lo.y = b.lo.y;
      if (b.lo.z < bounds.lo.z) bounds.lo.z = b.lo.z;
      if (b.hi.x > bounds.hi.x) bounds.hi.x = b.hi.x;
      if (b.hi.y > bounds.hi.y) bounds.hi.y = b.hi.y;
      if (b.hi.z > bounds.hi.z) bounds.hi.z = b.hi.z;
    }
  }

  /* Narrows [tmin, tmax] to the ray parameters inside the slab lo..hi along
   * one axis. Returns false if the ray misses the slab entirely.
   *
   * inv is 1 / (ray direction along this axis), or 0 if the ray is (nearly)
   * parallel to the slab
   */
  static bool clip_slab(Fixed24 o, Fixed24 inv, Fixed24 lo, Fixed24 hi,
                        Fixed24& tmin, Fixed24& tmax) {
    if (inv.n == 0) {
      // Parallel: inside the slab everywhere or nowhere
      return o >= lo && o <= hi;
    }

    Fixed24 t1 = (lo - o) * inv;
    Fixed24 t2 = (hi - o) * inv;
    if (t1 > t2) {
      Fixed24 tmp = t1;
      t1 = t2;
      t2 = tmp;
    }

    if (t1 > tmin) tmin = t1;
    if (t2 < tmax) tmax = t2;

    return tmin <= tmax;
  }

  /* Returns the entry parameter t of the ray into box b, or a negative number
   * if it misses (or starts inside)
   */
  static Fixed24 box_intersect(Ray& ray, Vec3& inv, Box& b) {
    Fixed24 tmin(-2000);
    Fixed24 tmax(2000);

    if (!clip_slab(ray.origin.x, inv.x, b.lo.x, b.hi.x, tmin, tmax)) return Fixed24(-1);
    if (!clip_slab(ray.origin.y, inv.y, b.lo.y, b.hi.y, tmin, tmax)) return Fixed24(-1);
    if (!clip_slab(ray.origin.z, inv.z, b.lo.z, b.hi.z, tmin, tmax)) return Fixed24(-1);

    return tmin.n > 1 ? tmin : Fixed24(-1);
  }

  /* Reciprocal of a ray direction component, or 0 if it is too small to
   * invert without overflowing the fixed point range
   */
  static Fixed24 safe_inverse(Fixed24 d) {
    if (d.n > -16 && d.n < 16) return Fixed24(0);
    return div(Fixed24(1), d);
  }

  /* Compute the t parameter of the nearest letter hit; t < 0 implies none
   */
  Fixed24 ray_intersect(Ray& ray) {
    Vec3 inv(safe_inverse(ray.dir.x), safe_inverse(ray.dir.y), safe_inverse(ray.dir.z));

    // Cheap rejection for rays nowhere near the letters. Rays which start
    // inside the bounds (e.g. reflections off a letter) are always tested.
    bool inside = ray.origin.x >= bounds.lo.x && ray.origin.x <= bounds.hi.x &&
                  ray.origin.y >= bounds.lo.y && ray.origin.y <= bounds.hi.y &&
                  ray.origin.z >= bounds.lo.z && ray.origin.z <= bounds.hi.z;
    if (!inside && box_intersect(ray, inv, bounds).n < 0) return Fixed24(-1);

    Fixed24 nearest(-1);
    for (uint8_t i = 0; i < count; i++) {
      Fixed24 t = box_intersect(ray, inv, boxes[i]);
      if (t.n > 1 && (nearest.n < 0 || t < nearest)) nearest = t;
    }

    return nearest;
  }

  Fixed24 ray_intersect_fast(Ray& ray) {
    return ray_intersect(ray);
  }

  bool shadow_intersect(Ray& ray) {
    Fixed24 t = ray_intersect(ray);
    return t.n > 1 && t < Fixed24(1);
  }

  /* Returns the outward normal of the box face nearest to a hit point
   */
  Vec3 normal_at(Vec3& hit) {
    const Fixed24 eps(0.01f);
    Fixed24 best(2000);
    Vec3 normal(0, 0, -1);

    for (uint8_t i = 0; i < count; i++) {
      Box& b = boxes[i];

      // Skip boxes this point isn't on
      if (hit.x < b.lo.x - eps || hit.x > b.hi.x + eps) continue;
      if (hit.y < b.lo.y - eps || hit.y > b.hi.y + eps) continue;
      if (hit.z < b.lo.z - eps || hit.z > b.hi.z + eps) continue;

      Fixed24 d[6] = {
        hit.x - b.lo.x, b.hi.x - hit.x,
        hit.y - b.lo.y, b.hi.y - hit.y,
        hit.z - b.lo.z, b.hi.z - hit.z,
      };

      for (uint8_t f = 0; f < 6; f++) {
        Fixed24 dist = d[f].n < 0 ? -d[f] : d[f];
        if (dist < best) {
          best = dist;
          int24_t sign = (f & 1) ? 1 : -1;
          normal = Vec3(f / 2 == 0 ? sign : 0,
                        f / 2 == 1 ? sign : 0,
                        f / 2 == 2 ? sign : 0);
        }
      }
    }

    return normal;
  }
};

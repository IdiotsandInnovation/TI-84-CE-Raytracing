#pragma once

/* A window cut into the left wall (x = -1) which is the scene's only light
 * source. Sunlight shines in through the glass, and looking through the glass
 * shows an ocean view: sky above the horizon and sea below it, chosen purely
 * from the direction of the view ray (the scenery is infinitely far away).
 *
 * The window is a rectangle in the wall's y/z coordinates. A white frame runs
 * around its edge, and two crossing mullions split the glass into four panes.
 */

#include "fixedpoint.h"
#include "vector.h"
#include "spectrum.h"

// The wall the window is cut into
const Fixed24 WINDOW_X(-1);

// Outer edge of the frame
const Fixed24 WINDOW_Y0(-0.35f);
const Fixed24 WINDOW_Y1( 0.65f);
const Fixed24 WINDOW_Z0( 1.95f);
const Fixed24 WINDOW_Z1( 3.45f);

// Width of the frame around the glass, and half-width of the mullions
const Fixed24 FRAME_WIDTH(0.04f);
const Fixed24 MULLION_HALF(0.02f);

// Mullion positions (the center of the window)
const Fixed24 MULLION_Y(0.15f);
const Fixed24 MULLION_Z(2.7f);

// Direction from the room toward the sun. The x component must be -1 so that
// stepping t units along it moves exactly t units toward the window wall.
// The sun is up and slightly behind the viewer, so its light lands on the
// right wall in a window-shaped patch.
Vec3 sun_dir(-1.0f, 0.4f, -0.1f);

// Sunlight strength divided by |sun_dir|, so dot(normal, sun_dir) * sun_scale
// is the lambertian term for a unit normal
const Fixed24 sun_scale(1.1f / 1.0820f);

/* Builds a Spectrum from linear components
 */
Spectrum rgb(float r, float g, float b) {
  Spectrum s;
  s.r = Fixed24(r);
  s.g = Fixed24(g);
  s.b = Fixed24(b);
  return s;
}

/* Multiplies two spectra component-wise
 */
Spectrum mul(Spectrum a, Spectrum b) {
  Spectrum s;
  s.r = a.r * b.r;
  s.g = a.g * b.g;
  s.b = a.b * b.b;
  return s;
}

/* Linearly interpolates from a (k = 0) to b (k = 1)
 */
Spectrum mix(Spectrum a, Spectrum b, Fixed24 k) {
  Spectrum s;
  s.r = a.r + (b.r - a.r) * k;
  s.g = a.g + (b.g - a.g) * k;
  s.b = a.b + (b.b - a.b) * k;
  return s;
}

// Linear color of sunlight (slightly warm)
const Spectrum SUN_COLOR = rgb(1.0f, 0.9f, 0.75f);

// Colors of the view outside (linear, before exposure is applied)
const Spectrum SKY_HORIZON = rgb(0.45f, 0.47f, 0.50f);
const Spectrum SKY_ZENITH  = rgb(0.10f, 0.22f, 0.50f);
const Spectrum SEA_HORIZON = rgb(0.18f, 0.28f, 0.34f);
const Spectrum SEA_DEEP    = rgb(0.02f, 0.09f, 0.17f);
const Spectrum SUN_DISK    = rgb(2.00f, 1.85f, 1.50f);

// Light the glass emits into the room for radiosity (diffuse skylight)
const Spectrum SKY_EMISSION = rgb(1.6f, 1.9f, 2.4f);

// Fill light on walls standing in for the many light bounces radiosity
// doesn't compute (multiplied by each wall's albedo)
const Fixed24 AMBIENT(0.06f);

// Shade of the window frame and mullions (matte white)
const Spectrum FRAME_COLOR = rgb(0.32f, 0.32f, 0.32f);

/* True if (y, z) on the window wall lies anywhere within the window, frame
 * included
 */
bool in_window_frame(Fixed24 y, Fixed24 z) {
  return y > WINDOW_Y0 && y < WINDOW_Y1 && z > WINDOW_Z0 && z < WINDOW_Z1;
}

/* True if (y, z) on the window wall lies on glass, not on the frame or the
 * mullions
 */
bool in_window_glass(Fixed24 y, Fixed24 z) {
  if (y <= WINDOW_Y0 + FRAME_WIDTH || y >= WINDOW_Y1 - FRAME_WIDTH) return false;
  if (z <= WINDOW_Z0 + FRAME_WIDTH || z >= WINDOW_Z1 - FRAME_WIDTH) return false;

  Fixed24 dy = y - MULLION_Y;
  Fixed24 dz = z - MULLION_Z;
  if (dy.n < 0) dy = -dy;
  if (dz.n < 0) dz = -dz;

  return dy > MULLION_HALF && dz > MULLION_HALF;
}

/* Returns the color of the scenery outside seen along direction dir
 */
Spectrum ocean_view(Vec3& dir) {
  Fixed24 horiz2 = sqr(dir.x) + sqr(dir.z);
  Fixed24 horiz = sqrt(horiz2);

  // Guard against looking straight up or down
  if (horiz < Fixed24(0.01f)) return dir.y.n > 0 ? SKY_ZENITH : SEA_DEEP;

  // Rise over run of the view ray; 0 is the horizon
  Fixed24 slope = div(dir.y, horiz);

  if (slope.n >= 0) {
    // The sun's disk, for views which line up with it (mostly in reflections)
    Fixed24 len2 = horiz2 + sqr(dir.y);
    Fixed24 len = sqrt(len2);
    Fixed24 cos_sun = div(dot(dir, sun_dir), len * Fixed24(1.0820f));
    if (cos_sun > Fixed24(0.997f)) return SUN_DISK;

    return mix(SKY_HORIZON, SKY_ZENITH, clamp01(slope * Fixed24(2.5f)));
  }

  Fixed24 down = -slope;
  Spectrum sea = mix(SEA_HORIZON, SEA_DEEP, clamp01(down * Fixed24(4)));

  // Wave crests: bands at regular distances across the water, which bunch up
  // toward the horizon due to perspective. Far away they blur into haze.
  if (down > Fixed24(0.05f)) {
    Fixed24 dist = div(Fixed24(1), down);
    if (((dist * Fixed24(3)).n >> POINT) & 1) {
      sea = sea * Fixed24(0.8f);
    }
  }

  return sea;
}

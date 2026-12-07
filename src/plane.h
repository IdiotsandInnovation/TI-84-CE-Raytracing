#pragma once

/* Implements a data structure and functions to represent planes
 * and compute intersections with them from view rays
 *
 * Planes can register the ray origin (camera position) before
 * computing intersections to avoid redundant computations when
 * the camera position is constant
 */

#include "vector.h"
#include "ray.h"
#include "color.h"
#include "texture.h"
#include "lightmap.h"

/* Planes are axis-aligned rectangles. `point` is the corner with the lowest
 * coordinates and `size` is the rectangle's extent along each axis (the
 * component along the normal is 0).
 */
struct Plane {
  Vec3 point;
  Vec3 normal;
  Vec3 size;
  Spectrum albedo;
  LightMap light_map;
  Texture* texture;

  // True for the wall with the window cut into it (see window.h)
  bool has_window;

  // Scales plane-local coordinates into the 2x2 range that lightmaps cover
  Vec3 lightmap_scale;

  // Area relative to a 2x2 plane, used to weight radiosity patches
  Fixed24 area_scale;

  // Precomputed value to speed up the math
  Fixed24 numerator;

  Plane(Vec3 _point, Vec3 _normal, Vec3 _size, Color _color, Texture *_texture,
        bool _has_window = false) {
    point   = _point;
    normal  = _normal;
    size    = _size;
    albedo = Spectrum(_color);
    texture = _texture;
    has_window = _has_window;

    lightmap_scale.x = size.x.n ? div(Fixed24(2), size.x) : Fixed24(0);
    lightmap_scale.y = size.y.n ? div(Fixed24(2), size.y) : Fixed24(0);
    lightmap_scale.z = size.z.n ? div(Fixed24(2), size.z) : Fixed24(0);

    // Two of the three components are nonzero; the third is the normal axis
    Fixed24 u = size.x.n ? size.x : size.y;
    Fixed24 v = size.z.n ? size.z : size.y;
    area_scale = u * v * Fixed24(0.25f);
  }

  /* Returns t if the hit at parameter t lies within this plane's rectangle,
   * otherwise a negative number
   */
  Fixed24 clip(Ray& r, Fixed24 t) {
    Vec3 hit_pos = r.at(t);
    hit_pos = hit_pos - point;

    if (hit_pos.x > size.x + Fixed24(.01f)) return Fixed24(-1);
    if (hit_pos.y > size.y + Fixed24(.01f)) return Fixed24(-1);
    if (hit_pos.z > size.z + Fixed24(.01f)) return Fixed24(-1);
    if (hit_pos.x < Fixed24(-.01f)) return Fixed24(-1);
    if (hit_pos.y < Fixed24(-.01f)) return Fixed24(-1);
    if (hit_pos.z < Fixed24(-.01f)) return Fixed24(-1);

    return t;
  }

  /* Precompute some of the ray intersection math which is not dependent on
   * ray direction. This only needs updated whenever the camera position
   * is changed
   */
  void register_camera(Vec3 &origin) {
    Vec3 offset = point - origin;

    numerator = dot(offset, normal);
  }

  /* Compute the t parameter where this ray intersects with the plane.
   * t < 0 implies no intersection
   * 
   * Requires register_camera to have been called earlier with the correct
   * camera position.
   */
  Fixed24 ray_intersect_fast(Ray &r) {
    Fixed24 t = div(numerator, dot(r.dir, normal));

    return clip(r, t);
  }

  /* Compute the t parameter where this ray intersects with the plane.
   * t < 0 implies no intersection
   *
   * This implementation does not rely on precomputed values, thus it
   * can be used for any ray r, although it will be somewhat slower
   */
  Fixed24 ray_intersect(Ray& r) {
    Vec3 offset = point - r.origin;

    Fixed24 t = div(dot(offset, normal), dot(r.dir, normal));

    return clip(r, t);
  }
};
#pragma once

#include "spectrum.h"
#include "ray.h"
#include "lightmap.h"

/* A vertical cylinder rounded off with a hemispherical dome on each end (a
 * capsule). `base` is the center of the bottom dome and `height` is the
 * length of the straight section; each dome adds `radius` beyond that.
 */
struct Cylinder {
  Vec3 base;
  Fixed24 radius;
  Fixed24 height;
  bool reflective;

  // Indirect illumination indexed by surface normal, like Sphere::light_map
  LightMap light_map;

  Cylinder(Vec3 _base, float _radius, float _height, bool _reflective) {
    base = _base;
    radius = Fixed24(_radius);
    height = Fixed24(_height);
    reflective = _reflective;
  }

  // Centers of the hemispheres which round off each end
  Vec3 top_center() {
    return Vec3(base.x, base.y + height, base.z);
  }

  Vec3 bottom_center() {
    return base;
  }

  // The straight section and the domes overlap slightly so fixed-point
  // rounding can't leave a gap at the seams
  Fixed24 seam_overlap() {
    return Fixed24(0.02f);
  }

  void consider_side_hit(Ray& ray, Fixed24 t, Fixed24& nearest) {
    if (t.n <= 1 || (nearest.n >= 0 && t >= nearest)) return;

    Vec3 hit = ray.at(t);
    if (hit.y < base.y - seam_overlap() ||
        hit.y > base.y + height + seam_overlap()) return;

    nearest = t;
  }

  void consider_dome_hit(Ray& ray, Fixed24 t, bool top, Fixed24& nearest) {
    if (t.n <= 1 || (nearest.n >= 0 && t >= nearest)) return;

    // Only the outward-facing half of each sphere belongs to its dome
    Vec3 hit = ray.at(t);
    if (top) {
      if (hit.y < base.y + height - seam_overlap()) return;
    } else {
      if (hit.y > base.y + seam_overlap()) return;
    }

    nearest = t;
  }

  void intersect_dome(Ray& ray, Vec3 center, bool top, Fixed24& nearest) {
    Vec3 offset = ray.origin - center;
    Fixed24 a = ray.dir.norm_squared();
    Fixed24 b2 = dot(offset, ray.dir);
    Fixed24 c = offset.norm_squared() - sqr(radius);
    Fixed24 d = sqr(b2) - (a * c);

    if (d.n < 0) return;

    Fixed24 root = sqrt(d);
    consider_dome_hit(ray, div(-b2 - root, a), top, nearest);
    consider_dome_hit(ray, div(-b2 + root, a), top, nearest);
  }

  Fixed24 ray_intersect(Ray& ray) {
    Fixed24 nearest(-1);

    // Straight section (infinite cylinder clipped to the section's height)
    Fixed24 dx = ray.origin.x - base.x;
    Fixed24 dz = ray.origin.z - base.z;
    Fixed24 a = sqr(ray.dir.x) + sqr(ray.dir.z);

    if (a.n != 0) {
      Fixed24 b2 = dx * ray.dir.x + dz * ray.dir.z;
      Fixed24 c = sqr(dx) + sqr(dz) - sqr(radius);
      Fixed24 discriminant = sqr(b2) - (a * c);

      if (discriminant.n >= 0) {
        Fixed24 root = sqrt(discriminant);
        consider_side_hit(ray, div(-b2 - root, a), nearest);
        consider_side_hit(ray, div(-b2 + root, a), nearest);
      }
    }

    // Rounded ends
    intersect_dome(ray, top_center(), true, nearest);
    intersect_dome(ray, bottom_center(), false, nearest);

    return nearest;
  }

  Fixed24 ray_intersect_fast(Ray& ray) {
    return ray_intersect(ray);
  }

  bool shadow_intersect(Ray& ray) {
    Fixed24 t = ray_intersect(ray);
    return t.n > 1 && t < Fixed24(1);
  }

  Vec3 normal_at(Vec3& hit) {
    Vec3 normal;

    if (hit.y > base.y + height) {
      normal = hit - top_center();
    } else if (hit.y < base.y) {
      normal = hit - bottom_center();
    } else {
      normal = Vec3(hit.x - base.x, Fixed24(0), hit.z - base.z);
    }

    normal.x = div(normal.x, radius);
    normal.y = div(normal.y, radius);
    normal.z = div(normal.z, radius);
    return normal;
  }
};

#pragma once

/* Initialization of scene parameters to create a Cornell Box lookalike
 *
 * Right now, scenes are composed of axis-aligned rectangles forming a closed
 * room (2 wide, 2 tall, running from z = -0.5 behind the camera to z = 4),
 * spheres, and a capsule. While sceneObj permits the possibility of storing all objects
 * in one array, we can make some assumptions about the geometry of the
 * scene (no interior planes, only spheres can cast shadows) due to how it
 * has been set up that allow for useful simplifications in other parts of
 * the code.
 * 
 * Basically, this could (and should) be generalized, but it was easier
 * to keep this more scene specific in the name of speed.
 */

#include "vector.h"
#include "plane.h"
#include "sphere.h"
#include "cylinder.h"
#include "window.h"
#include "letters.h"

Plane sceneObjs[6] = {
  // Floor, ceiling
  Plane(Vec3(-1.0f, -1.0f, -0.5f), Vec3( 0,  1,  0), Vec3(2.0f, 0.0f, 4.5f),
        fromRGB(29, 24, 18), &wood_tex),
  Plane(Vec3(-1.0f,  1.0f, -0.5f), Vec3( 0, -1,  0), Vec3(2.0f, 0.0f, 4.5f),
        fromRGB(24, 24, 24), nullptr),
  // Left wall, with the window (see window.h)
  Plane(Vec3(-1.0f, -1.0f, -0.5f), Vec3( 1,  0,  0), Vec3(0.0f, 2.0f, 4.5f),
        fromRGB(24,  9,  9), nullptr, true),
  // Right wall
  Plane(Vec3( 1.0f, -1.0f, -0.5f), Vec3(-1,  0,  0), Vec3(0.0f, 2.0f, 4.5f),
        fromRGB( 9,  9, 26), nullptr),
  // Far wall
  Plane(Vec3(-1.0f, -1.0f,  4.0f), Vec3( 0,  0, -1), Vec3(2.0f, 2.0f, 0.0f),
        fromRGB(24, 24, 24), nullptr),
  // Matte white wall behind the viewer
  Plane(Vec3(-1.0f, -1.0f, -0.5f), Vec3( 0,  0,  1), Vec3(2.0f, 2.0f, 0.0f),
        fromRGB(27, 27, 27), nullptr)
};

Sphere spheres[2] = {
  Sphere(Vec3(0, 0, 3), .4f, nullptr, true),
  Sphere(Vec3(0, 0, 3), .4f, nullptr, true)
};

// A white vertical cylinder with rounded ends. The lowest point of its bottom
// dome sits at the point where the two spheres touch, (0, -0.6, 3) (sphere
// positions are set in scene_init), so the dome's center is one radius above
// that. It extends upwards and the top dome's apex stays below the ceiling.
Cylinder cylinder(Vec3(0.0f, -0.3f, 3.0f), .3f, .9f, true);

// Reflective 3D letters standing on the floor in front of the left sphere
Letters letters(letter_boxes, NUM_LETTER_BOXES, true);

/* Returns true if the ray hits a sphere, the capsule, or the letters with
 * 0 < t < 1.
 *
 * We are assuming here that the walls never cast shadows (the room is convex)
 */
bool compute_shadow(Ray& ray) {
  for (Sphere& sphere : spheres) {
    if (sphere.shadow_intersect(ray)) return true;
  }

  if (cylinder.shadow_intersect(ray)) return true;

  if (letters.shadow_intersect(ray)) return true;

  return false;
}

/* Returns the strength of the sunlight reaching point p, with unit surface
 * normal n, through the window glass. Zero when facing away from the sun,
 * when the line toward the sun misses the glass, or when an object blocks it.
 */
Fixed24 sun_light(Vec3 p, Vec3 n) {
  Fixed24 lambert = dot(n, sun_dir);
  if (lambert.n <= 0) return Fixed24(0);

  // Distance from p to the window wall along x; since sun_dir.x = -1 this is
  // also the ray parameter at which a ray along sun_dir reaches the wall
  Fixed24 t = p.x - WINDOW_X;
  if (t.n <= 0) return Fixed24(0);

  Fixed24 y = p.y + t * sun_dir.y;
  Fixed24 z = p.z + t * sun_dir.z;
  if (!in_window_glass(y, z)) return Fixed24(0);

  // Scale the ray so it reaches the window at parameter 1
  Ray to_window(p, sun_dir * t);
  if (compute_shadow(to_window)) return Fixed24(0);

  return lambert * sun_scale;
}
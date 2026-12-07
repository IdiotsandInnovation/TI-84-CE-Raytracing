#pragma once

/* A generic container for both types of scene objects (planes and spheres)
 *
 * This is used in main to reuse shading code between both object types
 */

#include "plane.h"
#include "sphere.h"
#include "cylinder.h"
#include "letters.h"

enum objType { PLANE, SPHERE, CYLINDER, LETTERS };

struct SceneObj {
  // This should probably be done as a union type
  Plane *plane;
  Sphere *sphere;
  Cylinder *cylinder;
  Letters *letters;
  objType type;

  SceneObj(void) {
    plane = nullptr;
    sphere = nullptr;
    cylinder = nullptr;
    letters = nullptr;
    type = PLANE;
  }

  SceneObj(Plane* _plane) {
    plane = _plane;
    sphere = nullptr;
    cylinder = nullptr;
    letters = nullptr;
    type = PLANE;
  }

  SceneObj(Sphere* _sphere) {
    plane = nullptr;
    sphere = _sphere;
    cylinder = nullptr;
    letters = nullptr;
    type = SPHERE;
  }

  SceneObj(Cylinder* _cylinder) {
    plane = nullptr;
    sphere = nullptr;
    cylinder = _cylinder;
    letters = nullptr;
    type = CYLINDER;
  }

  SceneObj(Letters* _letters) {
    plane = nullptr;
    sphere = nullptr;
    cylinder = nullptr;
    letters = _letters;
    type = LETTERS;
  }
};
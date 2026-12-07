#include <tice.h>
#include <graphx.h>
#include <math.h>
#include <stdlib.h>

#include "fixedpoint.h"
#include "vector.h"
#include "ray.h"
#include "plane.h"
#include "sphere.h"
#include "sceneObj.h"
#include "color.h"
#include "spectrum.h"
#include "texture.h"
#include "lightmap.h"
#include "scene.h"
#include "radiosity.h"

// The base pointer for VRAM
volatile Color* VRAM = (Color*)0xD40000;

Ray ray;
Vec3 hit_pos;

// Grain controls the granularity of the output render
// For full resolution, each pixel is a 1x1 square, although
// higher granularity can speed up render time
const uint8_t grain = 1;
// Supersampling allows for rendering of a scene at a resolution
// higher than the display hardware allows by rendering rectangular
// sections of pixels which fill the screen. This line will enable
// 2x2 supersampling for an output image with resolution 640 x 480
//const uint8_t supersample = 2;
const uint8_t supersample = 1;

const int24_t mid_x = LCD_WIDTH / 2;
const int24_t mid_y = LCD_HEIGHT / 2;

Vec3 cam_origin(0, 0, 0);
const Fixed24 cam_scl(1.0f / LCD_HEIGHT);

Fixed24 exposure(3.0f);

// Position to set the view ray along each axis when starting a new row or
// column of our raster scan
Fixed24 left;
Fixed24 top;

// The offset from the VRAM base of the pixel we are currently computing
uint24_t pixelOff = 0;

/* Initializes scene variables, and registers the camera with all scene objects
 */
void scene_init() {
  // The scene is lit by sunlight through the window on the left wall; see
  // window.h for its position and the sun's direction

  //cam_origin.x = Fixed24(-0.5f);
  //cam_origin.y = Fixed24(-0.5f);
  //cam_origin.z = Fixed24( 1.5f);


  spheres[0].point.x = Fixed24(-.4f);
  spheres[0].point.y = Fixed24(-.6f);
  spheres[0].point.z = Fixed24(3.0f);

  spheres[1].point.x = Fixed24(.4f);
  spheres[1].point.y = Fixed24(-.6f);
  spheres[1].point.z = Fixed24(3.0f);

  // Lighting initialization
  compute_illumination();
  compute_radiosity();

  left = Fixed24(-mid_x - grain) * cam_scl;
  top  = Fixed24( mid_y - grain) * cam_scl;

  // Register all scene objects with the camera
  for (Plane& obj : sceneObjs) {
    obj.register_camera(cam_origin);
  }

  for (Sphere& obj : spheres) {
    obj.register_camera(cam_origin);
  }
}

// Maximum number of mirror bounces before falling back to diffuse shading.
// Prevents infinite recursion between mirrors facing each other.
const uint8_t max_reflect_depth = 3;

// How mirror-like reflective shapes are: the shaded color is this fraction
// reflection and the rest matte white
const Fixed24 reflectance(0.35f);

// The letters' front and back faces are slightly shinier than the shapes
// (their side faces are perfect mirrors)
const Fixed24 letter_reflectance(0.6f);

Spectrum compute_ray(Ray& ray, bool from_cam, uint8_t depth = 0);

/* Traces a mirror reflection of `ray` about `normal` at `hit`, scaled by
 * the given reflectance
 */
Spectrum compute_reflection(Ray& ray, Vec3& hit, Vec3& normal, uint8_t depth,
                            Fixed24 reflectance = ::reflectance) {
  Vec3 reflection = ray.dir - (normal * (Fixed24(2) * dot(ray.dir, normal)));

  // Start just off the surface along the normal (not along the reflection,
  // which near a corner can push the origin through an adjacent surface)
  Ray reflect_ray(hit + (normal * Fixed24(0.01f)), reflection);

  Spectrum color = compute_ray(reflect_ray, false, depth + 1);

  color.r = color.r * reflectance;
  color.g = color.g * reflectance;
  color.b = color.b * reflectance;

  return color;
}

/* Given a ray and hit information, computes the shading of the provided
 * object at the hit point
 */
Spectrum compute_shading(Ray& ray, Vec3 &hit_pos, SceneObj &obj, uint8_t depth) {
  Vec3 normal;
  Spectrum color;
  
  switch (obj.type) {
  case PLANE: {
    Plane& plane = *obj.plane;
    normal = plane.normal;

    if (plane.has_window && in_window_frame(hit_pos.y, hit_pos.z)) {
      // Looking out of the window: the view only depends on ray direction
      if (in_window_glass(hit_pos.y, hit_pos.z)) return ocean_view(ray.dir);

      return FRAME_COLOR;
    }

    // Sample the lightmap with respect to the plane origin, scaled so the
    // whole plane maps onto the lightmap's 2x2 range
    Vec3 sample_pos = (hit_pos - plane.point) * plane.lightmap_scale;
    color = plane.light_map.sample(sample_pos, plane.normal);

    // Fill light for bounces beyond what radiosity computes
    color += plane.albedo * AMBIENT;

    // Direct sunlight through the window
    Fixed24 sun = sun_light(hit_pos, normal);
    if (sun.n > 0) {
      color += mul(plane.albedo, SUN_COLOR) * sun;
    }

    // If this object has a texture
    if (plane.texture != nullptr) {
      // Remove the flat albedo
      color.r = div(color.r, plane.albedo.r);
      color.g = div(color.g, plane.albedo.g);
      color.b = div(color.b, plane.albedo.b);

      // Sample the precise albedo from the texture, and apply that one.
      // Textures cover a 2x2 area and repeat; the origin is chosen so the
      // texture lands where it did when the room was a 2x2x2 box (z = 2..4)
      Vec3 tex_pos = hit_pos - Vec3(-1, -1, 2);
      const int24_t wrap_mask = (2 << POINT) - 1;
      tex_pos.x.n &= wrap_mask;
      tex_pos.y.n &= wrap_mask;
      tex_pos.z.n &= wrap_mask;

      Spectrum tex_color(plane.texture->sample(tex_pos, plane.normal));

      color.r = color.r * tex_color.r;
      color.g = color.g * tex_color.g;
      color.b = color.b * tex_color.b;
    }

    return color;
  }

  case SPHERE: {
    normal = hit_pos - obj.sphere->point;
    normal.x = div(normal.x, obj.sphere->radius);
    normal.y = div(normal.y, obj.sphere->radius);
    normal.z = div(normal.z, obj.sphere->radius);

    color = obj.sphere->light_map.sample(normal);

    // Direct sunlight, tested from just off the surface to avoid
    // self-shadowing
    color += SUN_COLOR * sun_light(hit_pos + (normal * Fixed24(0.01f)), normal);

    // Blend in a reflection. This must come last: tracing the reflection
    // overwrites the global hit_pos
    if (obj.sphere->reflective && depth < max_reflect_depth) {
      color = color * (Fixed24(1) - reflectance);
      color += compute_reflection(ray, hit_pos, normal, depth);
    }

    return color;
  }

  case CYLINDER: {
    // Shaded like a sphere: indirect light from the lightmap plus direct
    // sunlight, with a partial reflection blended in if reflective
    normal = obj.cylinder->normal_at(hit_pos);

    color = obj.cylinder->light_map.sample(normal);

    color += SUN_COLOR * sun_light(hit_pos + (normal * Fixed24(0.01f)), normal);

    if (obj.cylinder->reflective && depth < max_reflect_depth) {
      color = color * (Fixed24(1) - reflectance);
      color += compute_reflection(ray, hit_pos, normal, depth);
    }

    return color;
  }

  case LETTERS: {
    normal = obj.letters->normal_at(hit_pos);

    // The side faces (everything except the front and back, i.e. normals
    // with no z component) are perfect mirrors
    if (obj.letters->reflective && normal.z.n == 0 && depth < max_reflect_depth) {
      return compute_reflection(ray, hit_pos, normal, depth, Fixed24(1));
    }

    // White base. The letters have no lightmap of their own, so borrow the
    // bounce light of the sphere right behind them, plus a white fill so they
    // stand out against the floor
    color = spheres[0].light_map.sample(normal);
    color += Spectrum(Fixed24(0.2f));

    color += SUN_COLOR * sun_light(hit_pos + (normal * Fixed24(0.01f)), normal);

    // Blend in a reflection (last, since it overwrites the global hit_pos)
    if (obj.letters->reflective && depth < max_reflect_depth) {
      color = color * (Fixed24(1) - letter_reflectance);
      color += compute_reflection(ray, hit_pos, normal, depth, letter_reflectance);
    }

    return color;
  }
  }

  return color;
  
}

/* Computes the scene color for a given ray
 */
Spectrum compute_ray(Ray &ray, bool from_cam, uint8_t depth) {
  Spectrum color(Fixed24(0));

  
  // Start the culling depth at 2000 units (practically infinity for FP24)
  Fixed24 min_t(2000);
  SceneObj closestObj;

  // Find the closest hit along our ray
  for (Plane& obj : sceneObjs) {
    Fixed24 t = from_cam ? obj.ray_intersect_fast(ray) : obj.ray_intersect(ray);

    // If we hit closer to the camera, keep this depth
    if (t.n > 1 && t < min_t) {
      closestObj = SceneObj(&obj);
      min_t = t;
    }
  }

  // Check if we hit any spheres
  for (Sphere& obj : spheres) {
    Fixed24 t = from_cam ? obj.ray_intersect_fast(ray) : obj.ray_intersect(ray);

    // If we hit closer to the camera, keep this depth
    if (t.n > 1 && t < min_t) {
      closestObj = SceneObj(&obj);
      min_t = t;
    }
  }

  // Check if we hit the cylinder
  {
    Fixed24 t = from_cam ? cylinder.ray_intersect_fast(ray) : cylinder.ray_intersect(ray);

    if (t.n > 1 && t < min_t) {
      closestObj = SceneObj(&cylinder);
      min_t = t;
    }
  }

  // Check if we hit the letters
  {
    Fixed24 t = from_cam ? letters.ray_intersect_fast(ray) : letters.ray_intersect(ray);

    if (t.n > 1 && t < min_t) {
      closestObj = SceneObj(&letters);
      min_t = t;
    }
  }

  // If we hit an object, compute the color of that object
  if (min_t < Fixed24(2000)) {
    hit_pos = ray.at(min_t);
    color = compute_shading(ray, hit_pos, closestObj, depth);
  }

  // Reflected rays are scaled by exposure once, when they return to the
  // camera ray
  if (depth > 0) return color;

  color.r = color.r * exposure;
  color.g = color.g * exposure;
  color.b = color.b * exposure;

  return color;
}

/*  Renders the scene in segments, each of which will the screen
 */
void render_supersample() {
  ray.origin = cam_origin;

  for (int24_t sy = 0; sy < supersample * LCD_HEIGHT; sy += LCD_HEIGHT) {
    for (int24_t sx = 0; sx < supersample * LCD_WIDTH; sx += LCD_WIDTH) {
      //Compute the camera ray for every pixel
      ray.dir.z = Fixed24(1);
      for (int24_t y = 0; y < LCD_HEIGHT; y++) {
        // Accumulate error over each row
        Color24 error(0, 0, 0);

        for (int24_t x = 0; x < LCD_WIDTH; x++) {
          // Increment the ray direction for each pixel we consider
          ray.dir.y = top  - (Fixed24(sy + y) * cam_scl * Fixed24(1.0f / supersample));
          ray.dir.x = left + (Fixed24(sx + x) * cam_scl * Fixed24(1.0f / supersample));

          Color24 color24 = compute_ray(ray, true).toColor24();

          color24 += error;

          VRAM[pixelOff++] = color24.toColor16(error);
        }
      }

      // Reset offset to the top-left corner
      pixelOff = 0;
    }
  }
}

/* Renders the scene at standard size (no supersampling)
 */
void render() {
  ray.origin = cam_origin;

  //Compute the camera ray for every pixel
  ray.dir.z = Fixed24(1);
  ray.dir.y = top;
  for (int24_t y = 0; y < LCD_HEIGHT; y += grain) {
    // Increment the ray direction for each pixel we consider
    ray.dir.y -= (cam_scl * grain);
    ray.dir.x = left;

    // Accumulate error over each row
    Color24 error(0, 0, 0);

    for (int24_t x = 0; x < LCD_WIDTH; x += grain) {
      ray.dir.x += (cam_scl * grain);

      Color24 color24 = compute_ray(ray, true).toColor24();
      
      color24 += error;

      Color color = color24.toColor16(error);

      // If we are granularity 1, just place the pixel sequentially
      if (grain == 1) {
        VRAM[pixelOff++] = color;
      }
      // Otherwise, fill a box with the color
      else {
        for (uint8_t py = 0; py < grain; py++) {
          for (uint8_t px = 0; px < grain; px++) {
            VRAM[(x + px) + (LCD_WIDTH * (y + py))] = color;
          }
        }
      }
    }
  }
}

int main(void)
{
  /* Clear the homescreen */
  os_ClrHome();

  scene_init();
  
  if (supersample == 1) {
    render();
  }
  else
  {
    render_supersample();
  }
  
  /* Waits for a key */
  while (!os_GetCSC());

  return 0;
}
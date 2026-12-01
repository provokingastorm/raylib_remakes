/*
 * shaders.h
 * ----------------------------------------------------------------------------
 * GLSL 330 source for the two shaders the game draws with, kept as C
 * strings so the game ships as a single executable.
 *
 * World shader (everything 3D)
 *   Lambert sun + hemisphere ambient + distance fog.  The second texture
 *   coordinate's x picks a material mode per vertex:
 *     0  lit          vertex color x tint
 *     1  facade       x facade texture; texture alpha marks lit windows,
 *                     which glow warm at night
 *     2  glow         emissive (lamps, signs, tail lights): brighter at night
 *     3  water        animated ripples and a sun glint
 *     4  chain link   lit, with a diamond mesh cut out (discard)
 *     5  unlit        color x texture alpha (blob shadows), fogged
 *     6  additive     color x texture, faded by fog (light pools, glows)
 *
 * Sky shader (fullscreen, drawn first)
 *   Rebuilds the view ray per pixel from the camera basis and paints a
 *   zenith-to-horizon gradient, a sun (or moon) disc with a halo, and stars
 *   at night.  The horizon color is also the fog color, so distant
 *   buildings melt into the sky.
 * ----------------------------------------------------------------------------
 */

#ifndef SHADERS_H
#define SHADERS_H

extern const char *const shader_world_vs;
extern const char *const shader_world_fs;
extern const char *const shader_sky_vs;
extern const char *const shader_sky_fs;

#endif /* SHADERS_H */

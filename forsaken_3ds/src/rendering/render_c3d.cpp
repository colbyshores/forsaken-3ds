/* render_c3d.cpp -- render.h for the 3DS, on citro3d (PICA200)
 *
 * The 3DS backend of the FS* / draw_* seam (render_vulkan.cpp is the PC one),
 * plus the c3d_* calls render.h declares under __3DS__. c3d_context_init runs
 * C3D_Init once, with a 16x (4 MB) command buffer. c3d_renderer_init, called
 * from render_init and idempotent, loads the vertex shader and creates the
 * render targets (left and right top-screen eyes, and the bottom screen,
 * where the HUD is drawn), the 4 MB linear vertex scratch, the ProcTex
 * wall-grain tables and the fragment-light setup for object shine.
 * FSBeginScene opens the frame on the live top-screen target and sets the GPU
 * state draws depend on; c3d_present ends it, and C3D_FrameEnd's display
 * transfer puts it on screen. c3d_transfer_eye moves the second stereo pass to
 * the right target.
 *
 * Top-screen modes (issue #8). The panel shows one of two geometries, never
 * both: the left/right eye pair (mono or stereoscopic 3D) or a single target for
 * the 800px wide mode, which is what the top screen is called when its long edge
 * runs 800 columns. c3d_set_top_mode swaps the pair for the wide target and back,
 * and it is the only code that touches the panel's display mode —
 * platform_update_top_screen (platform_3ds/main_3ds.cpp) calls it once per
 * rendered frame before FSBeginScene, with the player's 800px Mode switch, the 3D
 * slider and the model's capability already resolved (rendering/wide_mode.h). The
 * swap is only legal between frames: the mode is read when a finished frame is
 * swapped in, so it waits for a blank first (deleting a target drains the GPU queue), and it frees
 * the old targets before making the new ones because the two configurations
 * together do not fit in VRAM. A switch that cannot get its target back restores
 * the 400x240 pair and says so rather than leaving the panel in a mode with
 * nothing behind it.
 *
 * 2x ANTIALIASING is a size, not a third mode, and it rides that same rebuild. The
 * PICA200 has no MSAA, so AA is supersampling: at 2x the live top target is twice
 * as wide along the panel's 240-line axis — 480x400 per eye, 480x800 wide — and the
 * display transfer that presents a finished frame box-averages each pair of samples
 * into one panel pixel (GX_TRANSFER_SCALE_X). The CPU does nothing for it and the
 * projection does not change; the GPU fills twice the samples, which is the whole
 * cost, and only the short axis doubles because doubling both would quadruple fill
 * for edges nobody sees at panel size. g_frame.topScale is the scale actually in
 * force, so a 2x the VRAM could not afford runs at 1x and everything that maps a
 * rect into a top target follows the size that exists.
 *
 * The engine never renders 800 wide or 480 across. The logical picture stays
 * 400x240 (5:3) in every mode and at every scale — render_info.ThisMode, the
 * projection and the 2D HUD are untouched — and FSSetViewPort (08_viewport.inc)
 * maps the logical rects onto whichever target is bound, doubling the axis that
 * runs along the long edge in wide mode and the axis across the panel's 240 lines
 * when the target is supersampled. Wide frames are mono by construction, so the
 * stereo memo and the eye transfer do not run in them.
 *
 * Concurrency limits unchanged: the main thread owns all GPU state, the music
 * thread never touches it, and the target swap happens on the main thread with no
 * frame open.
 *
 * Engine vertex, index and normal buffers are linearAlloc memory holding
 * engine-format vertices. draw_render_object converts each texture group's
 * LVERTEX / TLVERTEX (packed colour) to gpu_vertex_t (36 bytes, float
 * colour) in the scratch and draws from there. Two caches skip that
 * conversion: the stereo memo lets the right eye resubmit what the left eye
 * converted (keyed by batch, so no draw is ever skipped), and in mono frames
 * level walls stay converted in retained linear buffers until a texture
 * animation step or c3d_release_level_cache.
 *
 * upload_matrices puts world_matrix in the shader's modelView uniform and
 * view x projection (with the PICA depth remap and the 90-degree screen
 * rotation) in projection, so the shader has world-space positions for its
 * per-vertex lighting: ambient plus up to GPU_MAX_LIGHTS point lights from
 * c3d_upload_xlights. Textures load as .t3x through Tex3DS from the HD pack
 * the memory tier selects, else from PNG converted to RGBA4444 and Morton
 * tiled. TexEnv modes: DIFFUSE (texture x vertex colour), AUX (walls, plus
 * ProcTex grain: "Wall detail"), OBJECT (models, plus fragment-light Phong
 * specular: "Object shine"). For full-screen cameras visi.cpp asks for
 * scissor mode: FSSetViewPort keeps the full viewport and scissors to the
 * group's rect, so adjacent groups share one projection. The bottom-screen
 * level map draws in its own pass with its own shader (14_automap.inc).
 *
 * Hard-won rules: initialise GPU state (AttrInfo, TexEnv, depth, cull,
 * uniforms) explicitly, since unset registers draw nothing without
 * crashing; and every draw needs its own C3D_GetBufInfo (bind_vertex_buffer).
 */

#ifdef __3DS__

#include <3ds.h>
#include <citro3d.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "rendering/render.h"
#include "rendering/stereomemo.h"
#include "rendering/texture.h"
#include "data/file.h"
#include "platform_3ds/main_3ds.h"
#include "rendering/lights.h"
#include "util/util.h"
#include "util/platform.h"
#include "game/oct2.h"

/* Defined further down; used above their definitions. */
void c3d_renderer_cleanup(void);
void GetRealLightAmbientWorldSpace(VECTOR *Pos, float *R, float *G, float *B, float *A);
#include "util/platform.h"
#include "game/camera.h"

/* ---- shader binary (compiled from shaders/render_c3d.v.pica) ---- */
#include "rendering/render_c3d_shbin.h"
/* ---- the bottom-screen map's shaders (shaders/automap.{v,g}.pica) ---- */
#include "rendering/automap_shbin.h"
#include "automap/automap_3ds.h"

/* ============================================================================
 * The rest of this translation unit is split, by concern, into the .inc slices
 * in rendering/c3d/ (the t2k pattern), so a search hit names the part of the
 * renderer it is in. They are not headers: no include guards, no includes of
 * their own, and they depend on the order below; the Makefile compiles *.cpp
 * only, so none becomes an object of its own. The preprocessor emits the same
 * token stream as the single file did, so the object code is unchanged and all
 * cross-function inlining stays. Adding, removing or reordering an include
 * below changes the program.
 * ========================================================================== */
#include "rendering/c3d/01_state.inc"
#include "rendering/c3d/02_level_cache.inc"
#include "rendering/c3d/03_context.inc"
#include "rendering/c3d/04_hud_screen.inc"
#include "rendering/c3d/05_shader.inc"
#include "rendering/c3d/06_matrices_lights.inc"
#include "rendering/c3d/07_scene.inc"
#include "rendering/c3d/08_viewport.inc"
#include "rendering/c3d/09_buffers.inc"
#include "rendering/c3d/10_texenv.inc"
#include "rendering/c3d/11_textures.inc"
#include "rendering/c3d/12_cpu_lighting.inc"
#include "rendering/c3d/13_draw.inc"
#include "rendering/c3d/14_automap.inc"

#endif /* __3DS__ */

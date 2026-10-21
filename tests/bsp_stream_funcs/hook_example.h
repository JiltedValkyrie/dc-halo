/* Example for  python tests/test_bsp_stream.py --hook tests/bsp_stream_funcs/hook_example.h
 * Included by tests/bsp_stream_test.c after the extracted level.c part, so every extracted static is visible here (by NEW's names).
 * hook_setup: once after the BSP is loaded (counts, chunks, vertices, xf, xf_out, xf_argb, chunk_order exist).
 * hook_frame: every frame after the camera (view_mat, frustum_x/y, near_z, frame_far_z) and screen_consts() are set, before build_chunk_order():
 *             run here whatever NEW's render_world does per frame for the BSP path (a prepass, a per-frame table reset, a vertex cache flush).
 * Example (NEW keeps a per-chunk projected-vertex cache in bsp_proj, filled by bsp_project_all()):
 *     static void hook_setup(void) { bsp_proj = malloc(counts[3] * 16); }
 *     static void hook_frame(void) { bsp_cache_stamp++; }
 */
static void hook_setup(void) {}
static void hook_frame(void) {}

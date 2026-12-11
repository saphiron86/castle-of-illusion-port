// Puts the emulated frame on screen with OpenGL: a plain nearest-neighbour stretch (with
// optional scanlines), hqx or cleanEdge upscaling, or the CRT shader (Enhancements > Graphics). See
// display.cpp.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

// CRT shader settings, modelled on Timothy Lottes' public-domain CRT shader.
struct CrtSettings {
    bool enabled = false;
    float scanline_sharpness = -8.0f;   // vertical beam shape: more negative = thinner, darker gaps
    float pixel_sharpness = -6.0f;      // horizontal beam shape: more negative = sharper pixels
    int mask_type = 4;                  // 0 none, 1 slot, 2 aperture grille, 3 stretched VGA, 4 VGA
    float mask_dark = 0.5f;             // brightness of the mask's dark phosphors
    float mask_light = 1.5f;            // and of its lit ones
    int mask_size = 1;                  // screen pixels per mask element
    float curvature_x = 0.0f;           // screen bulge (0 = flat)
    float curvature_y = 0.0f;
    float glow = 0.14f;                 // bloom: a wide blur of the picture added on top
    float brightness = 1.5f;
};

// A frame split into layers, for hqx with smooth scrolling (see display.cpp).
struct LayeredFrame {
    static constexpr int kLayers = 7;
    // Back to front: plane B low, plane A low, sprites low, plane B high, plane A high,
    // sprites moving with the background camera, sprites high; 0xAARRGGBB, 0 = transparent;
    // each width x height.
    const uint32_t* layers[kLayers];
    int width, height;          // texels: the picture plus `margin` on each side
    int margin;
    int clip_left, clip_right;  // game pixels across that are shown; black outside
    const float* shifts;        // per line, 4 floats: how far right to move plane A's
                                // layers, the sprites', plane B's and the background-camera
                                // sprites', in game pixels
    const uint32_t* backdrop;   // per line, 0xAARRGGBB
    // Smooth Water: plane A's translucent water, low and high priority, premultiplied
    // 0xAARRGGBB (0 = none), each width x height, laid over the layers behind it after plane
    // A's layer of the same priority (moving with it); nullptr: none.
    const uint32_t* water[2] = {nullptr, nullptr};
    // When set, the layers are these textures (RGBA, width x height; --gpu-vdp drew them) and
    // `layers` is not read: no upload, and each layer is upscaled whole, unless its bit in
    // `empty` says it is clear.
    const unsigned* textures = nullptr;
    unsigned empty = 0;         // (with textures) bit i: layer i is clear
    // (With textures) bit i: layer i has pixels only within areas[i] (left, top, right, bottom,
    // in texels, exclusive), so the upscalers work there alone; otherwise anywhere.
    unsigned has_area = 0;
    int areas[kLayers][4] = {};
    // With textures: Smooth Water's two layers as textures (RGBA, premultiplied; --gpu-vdp drew
    // them), or nullptr for none (`water` is not read).
    const unsigned* water_textures = nullptr;
};

// Co-op Zoom (CoopZoom in coop.h): the part of the screen above `split` (0-1 of its height)
// shows this rectangle of the picture (left, top, width and height, each 0-1 of the picture),
// enlarged or reduced, and the part below it (the game's HUD) the hud_ rectangle. The screen
// has the shape screen_width x screen_height (game pixels), whatever the picture's. width 0:
// no zoom, the picture as it is. `resample`: the view isn't at the usual scale, so sharp
// pixels are blended at their edges.
struct ZoomView {
    float left = 0, top = 0, width = 0, height = 0;
    float split = 1;
    float hud_left = 0, hud_top = 0, hud_width = 0, hud_height = 0;
    float screen_width = 0, screen_height = 0;
    bool resample = false;
    bool on() const { return width > 0; }
};

// The `hqx` value that picks cleanEdge (torcado's upscaler, display.cpp) instead of hqx; it
// draws at the window's scale rounded up, so it takes no scale of its own.
constexpr int kCleanEdge = 5;

class Display {
public:
    // Call with the window's OpenGL context current. Returns false (with a message) if the
    // OpenGL functions or shaders could not be set up.
    bool init(SDL_Window* window);
    void shutdown();

    // Draws the frame letterboxed into the window. `pixels` is 0xAARRGGBB, `width` x `height`
    // texels, showing `logical_width` game pixels across (width is a multiple of it when
    // smooth scrolling draws several texels per game pixel). `scanlines` is the strength of
    // the simple scanlines in percent (0 = off), used when the CRT shader is off. `hqx` is
    // the hqx scale (2-4, anything else = off), used when the CRT shader is off and the
    // frame has one texel per game pixel.
    void draw(const uint32_t* pixels, int width, int height, int logical_width, const CrtSettings& crt,
              int scanlines, int hqx);
    // When set, draw() takes the frame from this texture (RGBA, the size draw is given) instead
    // of uploading `pixels` (--gpu-vdp: the GPU drew the frame).
    unsigned source_texture = 0;
    // The source texture's size when it isn't the size draw is given (an art pack's picture,
    // 4 texels a game pixel each way); 0 = the same.
    int source_width = 0, source_height = 0;

    // Draws a layered frame through hqx at scale `hqx` (2-4), or cleanEdge (kCleanEdge).
    // Returns false, drawing nothing, if that upscaler is not available.
    bool draw_layers(const LayeredFrame& frame, int scanlines, int hqx);
    bool hqx_available() const { return hqx_ready; }
    bool clean_edge_available() const { return clean_edge != 0; }
    float clean_edge_line_width = 1.0f;     // how wide its diagonal lines are drawn (0.45-1.14)
    ZoomView zoom;                          // Co-op Zoom, for draw and draw_layers (not Android's half-size CRT)

    // Reads back the window's current picture as RGB rows, top first (for testing).
    bool read_window(std::vector<uint8_t>& rgb, int& width, int& height);
    // The same as RGBA, bottom row first, as read (a screenshot turns it on its own thread).
    void read_window_rgba(std::vector<uint8_t>& rgba, int& width, int& height);
    // The same for the game's picture alone (the last frame's letterboxed area), drawn but
    // not yet overlaid by the menu: save state thumbnails.
    bool read_picture(std::vector<uint8_t>& rgb, int& width, int& height);
    // A texture (linear filtering) holding `rgb` rows, top first; `reuse`: one to refill.
    // Draws a texture (rgb_texture's) over the last frame: a rectangle of its area, each number
    // 0-1 of it (left, top, width, height).
    void draw_over(unsigned texture, int texture_width, int texture_height, float left, float top, float width, float height);
    unsigned rgb_texture(const uint8_t* rgb, int width, int height, unsigned reuse = 0);
    // RGBA pixels, nearest filtering (pixel art drawn larger stays sharp).
    unsigned rgba_texture(const uint8_t* rgba, int width, int height);
    void free_texture(unsigned texture);

private:
    void read_rgb(int x, int y, int width, int height, std::vector<uint8_t>& rgb);
    SDL_Window* window = nullptr;
    unsigned texture = 0, program = 0, vao = 0;
    unsigned over_fbo = 0;                      // (draw_over)
    int picture_x = 0, picture_y = 0, picture_w = 0, picture_h = 0;    // the last picture's area (GL, from the bottom)
    int tex_width = 0, tex_height = 0;
    // The CRT shader at half size and the pass enlarging it (Android only; see draw()).
    unsigned crt_finish = 0, crt_half = 0, crt_half_fbo = 0;
    int crt_half_width = 0, crt_half_height = 0;

    // One hqx run's textures: the pattern index and the enlarged colour (for layers, with the
    // alpha in A: kHqxLayerBlend).
    struct HqxTarget {
        unsigned index = 0, index_fbo = 0, color = 0, color_fbo = 0;
        int width = 0, height = 0, scale = 0;
    };
    struct Layer {
        unsigned source = 0;
        int width = 0, height = 0;
        HqxTarget hqx;
        unsigned merged = 0, merged_fbo = 0;    // colour and alpha in one, own pixels opaque
        int merged_width = 0, merged_height = 0;
        bool cleared = false;                   // empty, and merged cleared to match
    };
    static constexpr int kLayers = LayeredFrame::kLayers;

    bool init_hqx();
    bool hqx_resize(HqxTarget& target, int width, int height, int scale);
    void hqx_free(HqxTarget& target);
    void hqx_run(HqxTarget& target, unsigned pass1, unsigned source);
    void hqx_layer(HqxTarget& target, unsigned source, unsigned fbo, const int* area);
    bool hqx_ready = false;
    int clean_edge_scale(int logical_width, int height) const;
    // cleanEdge's first pass's output, per source pixel: one for each layer and one for a whole
    // frame, so no pass has to wait for the one before to finish reading it (a phone's GPU
    // would otherwise run the layers one after another).
    struct CleanCodes {
        unsigned texture = 0, fbo = 0;
        int width = 0, height = 0;
    };
    // `area` (left, top, right, bottom, in source texels; nullptr: all of it) limits the work
    // to where the source has pixels; the rest of the output is left transparent.
    void clean_edge_run(unsigned source, int width, int height, int scale, unsigned fbo, bool opaque, CleanCodes& codes,
                        const int* area = nullptr);
    unsigned clean_edge = 0, clean_edge_draw = 0, clean_flat = 0, clean_flat_fbo = 0;
    int clean_flat_width = 0, clean_flat_height = 0;
    CleanCodes clean_codes[kLayers + 1];        // the layers', then a whole frame's
    unsigned hqx_pass1 = 0, hqx_pass1_layer = 0, hqx_pass2 = 0, composite = 0, hqx_layer_blend = 0, layer_merge_blend = 0, hqx_lut[3] = {};
    HqxTarget hqx_flat;
    Layer layers[kLayers];
    unsigned line_shifts = 0, line_backdrop = 0;
    unsigned water[2] = {};                     // Smooth Water's layers (LayeredFrame::water)
};

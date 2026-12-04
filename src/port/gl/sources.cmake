# The OpenGL ES 3 backend: shader programs, the frame renderer, texture and light-grid uploads, the touch controls'
# layer and GPU timing.
list(APPEND PORT_SOURCES
    port/gl/gl_program.cpp port/gl/gl_renderer.cpp port/gl/game_textures.cpp port/gl/light_grid.cpp port/gl/gpu_timer.cpp
    port/gl/controls_layer.cpp
)

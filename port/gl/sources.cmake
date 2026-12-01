# The OpenGL ES 3 backend: shader programs, the frame renderer, texture and light-grid uploads, the touch controls'
# layer and GPU timing.
list(APPEND PORT_SOURCES
    gl/gl_program.cpp gl/gl_renderer.cpp gl/game_textures.cpp gl/light_grid.cpp gl/gpu_timer.cpp
    gl/controls_layer.cpp
)

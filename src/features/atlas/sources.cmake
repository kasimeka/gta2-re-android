# Small game textures share atlas pages, so frames draw with far fewer calls.
gta2_optional_slice(TEXTURE_ATLAS ON features/atlas/atlas.cpp OFF features/atlas/atlas_off.cpp)

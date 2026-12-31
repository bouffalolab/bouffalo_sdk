add_library(vorbis OBJECT
    src/mdct.c
    src/smallft.c
    src/block.c
    src/envelope.c
    src/window.c
    src/lsp.c
    src/lpc.c
    src/analysis.c
    src/synthesis.c
    src/psy.c
    src/info.c
    src/floor1.c
    src/floor0.c
    src/res0.c
    src/mapping0.c
    src/registry.c
    src/codebook.c
    src/sharedbook.c
    src/lookup.c
    src/bitrate.c
    src/vorbisfile.c
    src/vorbisenc.c
)

target_link_libraries(vorbis PUBLIC ogg)

target_include_directories(vorbis PRIVATE
    src
)

target_compile_options(vorbis PRIVATE -Wunused-variable)

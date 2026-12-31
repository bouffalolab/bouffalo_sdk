add_library(speexdsp OBJECT
    src/preprocess.c
    src/jitter.c
    src/mdf.c
    src/fftwrap.c
    src/filterbank.c
    src/resample.c
    src/buffer.c
    src/scal.c
    src/kiss_fft.c
    src/kiss_fftr.c
)

target_compile_options(speexdsp PRIVATE -UHAVE_CONFIG_H)

target_compile_definitions(speexdsp PRIVATE
    DB_DOWN_441_PATCH
    DISABLE_FLOAT_API
    FIXED_POINT
    USE_KISS_FFT
)

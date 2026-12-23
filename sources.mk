# The parts of liblzma that are built: all but threads and the hardware queries.
UPSTREAM = $(filter-out %_mt.c %/outqueue.c %/hardware_physmem.c %/hardware_cputhreads.c %_small.c, \
             $(wildcard upstream/liblzma/*/*.c))
HEADERS  = $(wildcard upstream/common/*.h upstream/liblzma/*/*.h upstream/liblzma/api/*.h \
             upstream/liblzma/api/lzma/*.h core/*.h)
APIINC   = -Iupstream/liblzma/api
# Object-like macros, because liblzma has a struct member called free, too.
LZDEFS   = -std=gnu11 -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ -DLZMA_API_STATIC \
           -Dmalloc=lzmac_malloc -Dcalloc=lzmac_calloc -Dfree=lzmac_free \
           -Icore -Iupstream/common $(APIINC) $(addprefix -Iupstream/liblzma/,common check lz rangecoder lzma delta simple)

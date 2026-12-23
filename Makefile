# Host build and test of the portable core.
CC     ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra
include sources.mk

# Per system: the amiga-dev container shares this directory.
B    = build/host-$(shell uname -s)
OBJS = $(UPSTREAM:upstream/liblzma/%.c=$(B)/%.o) $(B)/lzmacore.o

.PHONY: test asan clean
test: $(B)/test_core $(B)/host_client $(B)/test_corpus
	$(B)/test_core
	$(B)/host_client
	$(B)/test_corpus tests/
# In a directory of its own, so that it does not mix with the normal build.
asan:
	$(MAKE) test B=build/asan-$(shell uname -s) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
$(B)/%.o: upstream/liblzma/%.c $(HEADERS) Makefile sources.mk
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LZDEFS) -c -o $@ $<
$(B)/lzmacore.o: core/lzmacore.c $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/test_core: tests/test_core.c $(OBJS) $(HEADERS)
	$(CC) $(CFLAGS) $(APIINC) -Icore -DLZMA_API_STATIC -o $@ $< $(OBJS)
$(B)/test_corpus: tests/test_corpus.c $(OBJS) $(HEADERS)
	$(CC) $(CFLAGS) $(APIINC) -Icore -DLZMA_API_STATIC -o $@ $< $(OBJS)
$(B)/host_client: tests/test_library.c $(OBJS) $(HEADERS)
	$(CC) $(CFLAGS) $(APIINC) -Icore -DLZMA_API_STATIC -o $@ $< $(OBJS)
clean:
	rm -rf build

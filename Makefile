.DELETE_ON_ERROR:
.DEFAULT_GOAL := all

BUILD ?= build
OUT ?= $(BUILD)
PKG_CONFIG ?= pkg-config
STD := -std=c17 -Wall -Wextra -Wpedantic
ifeq ($(SANITIZE),1)
CFLAGS ?= -O1 -g
SAN := -fsanitize=address,undefined
SAN_CFLAGS := $(SAN) -fno-sanitize-recover=all -fno-omit-frame-pointer -UNDEBUG
else
CFLAGS ?= -O2 -DNDEBUG
endif

ifneq ($(MAKECMDGOALS),clean)
SDL_LIBS := $(shell $(PKG_CONFIG) --libs 'sdl3 >= 3.2')
ifneq ($(.SHELLSTATUS),0)
$(error Building nitrostack requires pkg-config and SDL3 >= 3.2)
endif
SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags 'sdl3 >= 3.2')
endif

FONT := vendor/fonts/jetbrains-mono-nerd/JetBrainsMonoNerdFont-Regular.ttf
EMOJI_FONT := vendor/fonts/noto-emoji/NotoEmoji.ttf
QUAD_SHADERS := quad.vert quad_solid.frag glyph.comp text.vert quad_text.frag quad_image.vert quad_image.frag mesh.vert mesh.frag
ASSET_SRC := $(BUILD)/font.c $(BUILD)/emoji_font.c $(QUAD_SHADERS:%=$(BUILD)/shader_%.c)
LIB_SRC := src/actions.c src/app.c src/color.c src/args.c src/batch.c src/capture.c src/events.c src/focus.c src/font.c src/present.c src/quads_gpu.c src/script.c src/spring.c src/text.c src/gpu/mesh.c vendor/md4c/md4c.c vendor/md4c/entity.c $(wildcard src/widgets/*.c)
LIB_OBJ := $(LIB_SRC:%.c=$(OUT)/%.o) $(patsubst $(BUILD)/%.c,$(OUT)/%.o,$(ASSET_SRC))
TEST_SRC := tests/run.c tests/actions.c tests/args.c tests/color.c tests/batch.c tests/events.c tests/focus.c tests/test_capture.c tests/text.c tests/script.c tests/spring.c tests/split.c tests/scroll.c tests/textfield.c tests/textarea.c tests/mesh.c tests/markdown.c tests/tree.c tests/picker.c tests/menu.c tests/confirm.c tests/tabs.c tests/notify.c tests/codeview.c
TEST_OBJ := $(TEST_SRC:%.c=$(OUT)/%.o)
comma := ,
LDLIBS += -lm
DEMO_OBJ := $(OUT)/examples/demo/main.o
GALLERY_OBJ := $(OUT)/examples/gallery/main.o
IMAGE_SMOKE_OBJ := $(OUT)/examples/image/main.o
MESH_SMOKE_OBJ := $(OUT)/tests/mesh_smoke.o

.PHONY: all test asan run-tests test-lisp test-dsh test-desktop test-desktop-sdk shaders clean
all: $(OUT)/libinfinityui.so $(OUT)/libinfinityui.a $(OUT)/nitrostack-demo $(OUT)/nitrostack-gallery $(OUT)/nitrostack-mesh-smoke

$(OUT)/vendor/md4c/%.o: CFLAGS += -Wno-maybe-uninitialized

$(OUT)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude -Isrc -Ivendor/md4c $(SDL_CFLAGS) $(CFLAGS) $(STD) $(SAN_CFLAGS) -fPIC -fvisibility=hidden -MMD -MP -c $< -o $@

$(BUILD)/bin2c: tools/bin2c.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -O2 $(STD) $< -o $@

$(BUILD)/font.c: $(FONT) $(BUILD)/bin2c
	$(BUILD)/bin2c ns_font $< > $@

$(BUILD)/emoji_font.c: $(EMOJI_FONT) $(BUILD)/bin2c
	$(BUILD)/bin2c ns_emoji_font $< > $@

$(BUILD)/shader_%.c: shaders/bin/%.spv $(BUILD)/bin2c
	$(BUILD)/bin2c ns_$(subst .,_,$*) $< > $@

shaders:
	@mkdir -p shaders/bin
	set -e; for shader in $(QUAD_SHADERS); do glslangValidator -V -o shaders/bin/$$shader.spv shaders/$$shader; done

$(OUT)/font.o $(OUT)/emoji_font.o $(QUAD_SHADERS:%=$(OUT)/shader_%.o): $(OUT)/%.o: $(BUILD)/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STD) $(SAN_CFLAGS) -fPIC -fvisibility=hidden -c $< -o $@

$(OUT)/libinfinityui.so: $(LIB_OBJ)
	$(CC) $(LDFLAGS) $(SAN) -shared -o $@ $^ $(SDL_LIBS) $(LDLIBS)

$(OUT)/libinfinityui.a: $(LIB_OBJ)
	$(AR) rcs $@ $^

$(OUT)/nitrostack-demo $(OUT)/nitrostack-gallery: $(OUT)/nitrostack-%: $(OUT)/examples/%/main.o $(OUT)/libinfinityui.so
	$(CC) $(LDFLAGS) $(SAN) -o $@ $< -L$(OUT) -linfinityui -Wl,-rpath,'$$ORIGIN' $(SDL_LIBS) $(LDLIBS)
$(OUT)/nitrostack-image-smoke: $(IMAGE_SMOKE_OBJ) $(OUT)/libinfinityui.so
	$(CC) $(LDFLAGS) $(SAN) -o $@ $< -L$(OUT) -linfinityui -Wl,-rpath,'$$ORIGIN' $(SDL_LIBS) $(LDLIBS)

$(OUT)/nitrostack-mesh-smoke: $(MESH_SMOKE_OBJ) $(OUT)/libinfinityui.so
	$(CC) $(LDFLAGS) $(SAN) -o $@ $< -L$(OUT) -linfinityui -Wl,-rpath,'$$ORIGIN' -lm $(SDL_LIBS) $(LDLIBS)

$(OUT)/run-tests: $(TEST_OBJ) $(OUT)/libinfinityui.a
	$(CC) $(LDFLAGS) $(SAN) -o $@ $^ $(foreach fn,malloc calloc realloc SDL_malloc SDL_calloc SDL_realloc,-Wl$(comma)--wrap=$(fn)) $(SDL_LIBS) $(LDLIBS)

run-tests: $(OUT)/run-tests
	$(OUT)/run-tests

test: $(ASSET_SRC)
	$(MAKE) OUT=$(BUILD)/asan SANITIZE=1 run-tests

test-lisp: all
	sbcl --script tests/lisp-test.lisp

# Protocol and state fixtures require neither a display nor model credentials.
test-dsh:
	sbcl --noinform --non-interactive --eval '(require :asdf)' --eval '(asdf:load-asd (truename "dsh-ui-sdk.asd"))' --eval '(asdf:test-system "dsh-ui-sdk")'
	sbcl --script tests/dsh-chat-test.lisp
	python3 tests/dsh-live.py

# Tests use the PID-routed native window. Run these targets serially.
test-desktop: all
	python3 tests/dsh-desktop-smoke.py

test-desktop-sdk: all
	python3 tests/dsh-desktop-smoke.py --mode gateway

asan: test
	$(MAKE) OUT=$(BUILD)/asan SANITIZE=1 all

clean:
	$(RM) -r $(BUILD)

-include $(LIB_OBJ:.o=.d) $(DEMO_OBJ:.o=.d) $(GALLERY_OBJ:.o=.d) $(IMAGE_SMOKE_OBJ:.o=.d) $(TEST_OBJ:.o=.d)

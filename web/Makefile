# La version web, avec Emscripten. Voir build.sh, qui la lance dans un conteneur.
SHELL := /bin/bash
RACINE := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
TRAVAIL ?= /tmp/paws-web
SORTIE ?= $(RACINE)/dist/web
VERSION := $(shell grep '^project' $(RACINE)/CMakeLists.txt | grep -o '[0-9][0-9.]*' | head -1)

PORTS := -sUSE_SDL=2 -sUSE_SDL_IMAGE=2 -sSDL2_IMAGE_FORMATS=png -sUSE_SDL_TTF=2 -sUSE_ZLIB=1
COMMUN := -pthread -fwasm-exceptions -w -Wno-c++11-narrowing -DNDEBUG -DIS_64BIT -DUSE_POPCNT -MMD -MP
APP := $(filter-out $(RACINE)/src/main.cpp,$(wildcard $(RACINE)/src/*.cpp)) $(wildcard $(RACINE)/web/*.cpp)
MOTEUR := $(filter-out %/main.cpp,$(wildcard $(RACINE)/third_party/stockfish/*.cpp $(RACINE)/third_party/stockfish/syzygy/*.cpp))
OBJETS := $(patsubst $(RACINE)/%.cpp,$(TRAVAIL)/%.o,$(APP) $(MOTEUR))
HABILLAGE := $(addprefix $(RACINE)/web/,coque.html avant.js progression.js sw.js manifest.webmanifest icone-180.png icone-192.png icone-512.png)

$(SORTIE)/index.html: $(TRAVAIL)/index.html
	mkdir -p $(SORTIE)
	cp $(TRAVAIL)/index.{html,js,wasm,data} $(RACINE)/web/{sw.js,manifest.webmanifest,icone-180.png,icone-192.png,icone-512.png} $(SORTIE)/
	v=$$(cat $(SORTIE)/index.html $(SORTIE)/sw.js $(SORTIE)/index.js $(SORTIE)/index.wasm $(SORTIE)/index.data | sha1sum | cut -c1-10); sed -i "s/__VERSION__/$$v/g; s/__OCTETS__/$$(stat -c %s $(SORTIE)/index.data)/g" $(SORTIE)/index.html
	touch $(SORTIE)/.nojekyll
	for f in COPYING LICENSE THIRD_PARTY_NOTICES; do cp $(RACINE)/$$f $(SORTIE)/$$f.txt; done

$(TRAVAIL)/index.html: $(OBJETS) $(HABILLAGE) $(shell find $(RACINE)/assets -type f ! -name .DS_Store | sed 's/ /\\ /g')
	em++ -O2 -pthread -fwasm-exceptions $(OBJETS) -o $@ $(PORTS) -lidbfs.js \
	  -sPTHREAD_POOL_SIZE=8 -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=1048576 -sDEFAULT_PTHREAD_STACK_SIZE=2097152 \
	  -sFORCE_FILESYSTEM=1 -sEXPORTED_RUNTIME_METHODS=FS -sENVIRONMENT=web,worker \
	  --preload-file $(RACINE)/assets@/assets --exclude-file '*.DS_Store' --shell-file $(RACINE)/web/coque.html --pre-js $(RACINE)/web/avant.js --pre-js $(RACINE)/web/progression.js

$(TRAVAIL)/third_party/%.o: $(RACINE)/third_party/%.cpp
	@mkdir -p $(@D)
	em++ -std=gnu++11 -O3 $(COMMUN) -c $< -o $@

$(TRAVAIL)/%.o: $(RACINE)/%.cpp
	@mkdir -p $(@D)
	em++ -std=gnu++17 -O2 $(COMMUN) -DPAWS_WEB '-DPAWS_VERSION="$(VERSION)"' $(PORTS) -I$(RACINE)/web/navigateur -I$(RACINE)/src -I$(RACINE)/third_party/stockfish -c $< -o $@

-include $(OBJETS:.o=.d)

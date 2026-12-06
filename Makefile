BUILD_TYPE ?= Release
PROJECT_NAME = $(shell cat build/CMakeCache.txt 2>/dev/null | grep CMAKE_PROJECT_NAME | cut -d '=' -f 2)
AUR_HELPER = paru

run: build
	./build/$(PROJECT_NAME)

init: CMakeLists.txt dep
	cmake -B build -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

build: init
	cmake --build build -j

clean:
	rm -rf build

debug:
	$(MAKE) BUILD_TYPE=Debug

dep: cmake/CPM.cmake

cmake/CPM.cmake:
	mkdir -p cmake
	wget -O $@ https://github.com/cpm-cmake/CPM.cmake/releases/latest/download/get_cpm.cmake


.PHONY: init build clean debug run dep

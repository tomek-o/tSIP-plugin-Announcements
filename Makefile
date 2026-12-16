# tSIP announcements plugin (plugin interface v2) - command line build
#
# Windows (MinGW 32-bit):
#   mingw32-make                  release build -> bin/Release/Announcements.dll (copied to tSIP Debug_Build / Release_Build phone directory)
#   mingw32-make CONFIG=debug     debug build   -> bin/Debug/Announcements.dll
#   mingw32-make test             schedule logic tests (bin/<config>/model_test.exe)
#   mingw32-make clean
# Linux (cross compilation, i686-w64-mingw32): make, make test (run with wine)

CONFIG ?= release
NAME = Announcements

ifeq ($(OS),Windows_NT)
	SHELL = cmd.exe
	CROSS ?=
	mkdir_p = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
	rm_rf = if exist "$(subst /,\,$(1))" rmdir /s /q "$(subst /,\,$(1))"
	COPY_TO_TSIP = 1
else
	CROSS ?= i686-w64-mingw32-
	mkdir_p = mkdir -p $(1)
	rm_rf = rm -rf $(1)
	COPY_TO_TSIP =
endif

CXX = $(CROSS)g++
WINDRES = $(CROSS)windres

JSON_SOURCES = \
	third_party/jsoncpp/src/lib_json/json_reader.cpp \
	third_party/jsoncpp/src/lib_json/json_value.cpp \
	third_party/jsoncpp/src/lib_json/json_writer.cpp

SOURCES = \
	src/main.cpp \
	src/Plugin.cpp \
	src/Player.cpp \
	src/Dialogs.cpp \
	src/Model.cpp \
	src/Utils.cpp \
	src/Log.cpp \
	$(JSON_SOURCES)

# plugin interface header: single copy in tSIP source tree (sibling directory)
TSIP_PHONE_DIR = ../tSIP/tSIP/phone

CXXFLAGS = -std=c++17 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 \
	-Ithird_party/jsoncpp/include -Isrc -I$(TSIP_PHONE_DIR)
LDFLAGS = -shared -static -Wl,--add-stdcall-alias
LIBS = -lcomctl32 -lcomdlg32 -lwinmm -lgdi32 -luser32

ifeq ($(CONFIG),debug)
	OUTDIR = bin/Debug
	OBJDIR = obj/Debug
	CXXFLAGS += -g
else
	OUTDIR = bin/Release
	OBJDIR = obj/Release
	CXXFLAGS += -Os
	LDFLAGS += -s
endif

TARGET = $(OUTDIR)/$(NAME).dll
OBJECTS = $(addprefix $(OBJDIR)/,$(SOURCES:.cpp=.o))
RES_OBJ = $(OBJDIR)/resource.o
COPY_STAMP = $(OUTDIR)/copied_to_tsip.stamp

.PHONY: all clean test screenshots

ifeq ($(COPY_TO_TSIP),1)
all: $(TARGET) $(COPY_STAMP)
else
all: $(TARGET)
endif

$(TARGET): $(OBJECTS) $(RES_OBJ)
	@$(call mkdir_p,$(OUTDIR))
	$(CXX) $(LDFLAGS) -o $@ $(OBJECTS) $(RES_OBJ) $(LIBS)

# marks successful copy to tSIP - copy is retried if it failed (e.g. DLL locked by running tSIP)
$(COPY_STAMP): $(TARGET)
	call copy_to_tsip.bat $(TARGET)
	@echo.> "$(subst /,\,$@)"

$(RES_OBJ): src/resource.rc src/resource.h src/version.h resources/tSIP.ico
	@$(call mkdir_p,$(OBJDIR))
	$(WINDRES) -O coff -Isrc $< -o $@

# bundled third-party jsoncpp: do not report its (harmless) warnings
$(OBJDIR)/third_party/%.o: CXXFLAGS += -Wno-unused-parameter -Wno-implicit-fallthrough -Wno-deprecated-copy

$(OBJDIR)/%.o: %.cpp
	@$(call mkdir_p,$(dir $@))
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

test: $(OUTDIR)/model_test.exe

$(OUTDIR)/model_test.exe: test/model_test.cpp src/Model.cpp src/Model.h $(filter $(OBJDIR)/third_party/%,$(OBJECTS))
	@$(call mkdir_p,$(OUTDIR))
	$(CXX) -std=c++17 -Wall -Wextra -Isrc -Ithird_party/jsoncpp/include -Os -static -o $@ test/model_test.cpp src/Model.cpp $(filter $(OBJDIR)/third_party/%,$(OBJECTS))

# documentation screenshots: window and dialogs rendered with example configuration -> docs/*.bmp
screenshots: $(OUTDIR)/screenshot.exe
	$(subst /,\,$(OUTDIR)/screenshot.exe) examples/school_pl/Announcements.cfg docs

$(OUTDIR)/screenshot.exe: test/screenshot.cpp src/Plugin.cpp src/Dialogs.cpp src/Player.cpp src/Model.cpp $(RES_OBJ) $(filter $(OBJDIR)/third_party/%,$(OBJECTS))
	@$(call mkdir_p,$(OUTDIR))
	$(CXX) $(CXXFLAGS) -municode -static -o $@ test/screenshot.cpp src/Player.cpp src/Model.cpp src/Utils.cpp src/Log.cpp \
		$(filter $(OBJDIR)/third_party/%,$(OBJECTS)) $(RES_OBJ) $(LIBS)

clean:
	-@$(call rm_rf,obj)
	-@$(call rm_rf,bin)

-include $(OBJECTS:.o=.d)

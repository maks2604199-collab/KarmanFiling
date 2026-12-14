#!/usr/bin/env python3
"""Patch raylib's Android makefile so the project C++17 sources can be packaged."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")

text = text.replace(
    "PROJECT_SOURCE_FILES ?= raylib_game.c",
    "PROJECT_SOURCE_FILES ?= main.cpp net_client.cpp"
)
text = text.replace(
    "OBJS = $(patsubst %.c, $(PROJECT_BUILD_PATH)/obj/%.o, $(PROJECT_SOURCE_FILES))",
    "OBJS = $(patsubst %.cpp, $(PROJECT_BUILD_PATH)/obj/%.o, $(filter %.cpp,$(PROJECT_SOURCE_FILES))) $(patsubst %.c, $(PROJECT_BUILD_PATH)/obj/%.o, $(filter %.c,$(PROJECT_SOURCE_FILES)))"
)
# Keep source files in the examples root so raylib's Makefile writes objects
# directly into its already-created obj directory (no nested output path).
# Add the ARM64 C++ compiler beside the ARM64 C compiler definition.
needle = "CC = $(ANDROID_TOOLCHAIN)/bin/aarch64-linux-android$(ANDROID_API_VERSION)-clang"
text = text.replace(needle, needle + "\nCXX = $(ANDROID_TOOLCHAIN)/bin/aarch64-linux-android$(ANDROID_API_VERSION)-clang++")

# C++17 compiler flags and standard runtime.
text = text.replace(
    "CFLAGS += -DANDROID -DPLATFORM_ANDROID",
    "CFLAGS += -DANDROID -DPLATFORM_ANDROID\nCXXFLAGS = -std=c++17 -fPIC -ffunction-sections -funwind-tables -fstack-protector-strong -Wall -Wextra -DANDROID -DPLATFORM_ANDROID"
)
text = text.replace(
    "LDLIBS = -lm -lc -lraylib -llog -landroid -lEGL -lGLESv2 -lOpenSLES -ldl",
    "LDLIBS = -lm -lc -lraylib -llog -landroid -lEGL -lGLESv2 -lOpenSLES -ldl -lc++_static -pthread"
)

# Link the native game through clang++ and compile .cpp translation units.
text = text.replace(
    "$(CC) -o $(PROJECT_BUILD_PATH)/lib/$(ANDROID_ARCH_NAME)/lib$(PROJECT_LIBRARY_NAME).so $(OBJS) -shared",
    "$(CXX) -o $(PROJECT_BUILD_PATH)/lib/$(ANDROID_ARCH_NAME)/lib$(PROJECT_LIBRARY_NAME).so $(OBJS) -shared"
)
insert = """
$(PROJECT_BUILD_PATH)/obj/%.o:%.cpp
\t$(CXX) -c $^ -o $@ $(INCLUDE_PATHS) $(CXXFLAGS) --sysroot=$(ANDROID_TOOLCHAIN)/sysroot
"""
anchor = "$(PROJECT_BUILD_PATH)/obj/%.o:%.c"
if insert.strip() not in text:
    text = text.replace(anchor, insert + "\n" + anchor)

# Current JDKs no longer ship jre/lib/rt.jar; compile against android.jar.
old_javac = "$(JAVA_HOME)/bin/javac -verbose -source 1.7 -target 1.7 -d $(PROJECT_BUILD_PATH)/obj -bootclasspath $(JAVA_HOME)/jre/lib/rt.jar -classpath $(ANDROID_HOME)/platforms/android-$(ANDROID_API_VERSION)/android.jar -d $(PROJECT_BUILD_PATH)/obj"
new_javac = "$(JAVA_HOME)/bin/javac --release 8 -classpath $(ANDROID_HOME)/platforms/android-$(ANDROID_API_VERSION)/android.jar -d $(PROJECT_BUILD_PATH)/obj"
text = text.replace(old_javac, new_javac)

# Use D8, which replaced dx in modern Android Build Tools.
text = text.replace(
    "$(ANDROID_BUILD_TOOLS)/dx --verbose --dex --output=$(PROJECT_BUILD_PATH)/bin/classes.dex $(PROJECT_BUILD_PATH)/obj",
    "find $(PROJECT_BUILD_PATH)/obj -name '*.class' -print0 | xargs -0 $(ANDROID_BUILD_TOOLS)/d8 --lib $(ANDROID_HOME)/platforms/android-$(ANDROID_API_VERSION)/android.jar --min-api 29 --output $(PROJECT_BUILD_PATH)/bin"
)

# raylib 5.5's Android makefile has an inverted resources-directory test.
# Make the copy conditional so an empty/missing resources folder is harmless.
text = text.replace(
    '@[ -d "$(PROJECT_RESOURCES_PATH)" ] || cp -rf $(PROJECT_RESOURCES_PATH) $(PROJECT_BUILD_PATH)/assets/$(PROJECT_RESOURCES_PATH)',
    '@if [ -d "$(PROJECT_RESOURCES_PATH)" ]; then cp -rf $(PROJECT_RESOURCES_PATH) $(PROJECT_BUILD_PATH)/assets/; fi'
)

# The client uses TCP sockets, so the APK must request internet access.
manifest_line = '@echo " <uses-sdk android:minSdkVersion="$(ANDROID_API_VERSION)" />" >> $(PROJECT_BUILD_PATH)/AndroidManifest.xml'
permission_line = '@echo " <uses-permission android:name=\\"android.permission.INTERNET\\" />" >> $(PROJECT_BUILD_PATH)/AndroidManifest.xml'
if permission_line not in text:
    text = text.replace(manifest_line, manifest_line + "\n" + permission_line)

path.write_text(text, encoding="utf-8")
print(f"Patched {path}")

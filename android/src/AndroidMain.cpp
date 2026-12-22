#ifdef __ANDROID__

#include <SDL.h>
#include <android/log.h>
#include <unistd.h>
#include <string>

extern "C" int orbiter_main(int argc, const char *argv[]);

extern "C" int SDL_main(int argc, char *argv[]) {
    const char *baseDir = SDL_AndroidGetExternalStoragePath();
    if (!baseDir || baseDir[0] == '\0') {
        baseDir = SDL_AndroidGetInternalStoragePath();
    }

    if (baseDir && baseDir[0] != '\0') {
        std::string dataDir = std::string(baseDir) + "/orbiter_data";
        if (chdir(dataDir.c_str()) == 0) {
            __android_log_print(ANDROID_LOG_INFO, "OrbiterMain",
                "Working directory set to %s", dataDir.c_str());
        } else {
            __android_log_print(ANDROID_LOG_WARN, "OrbiterMain",
                "Failed to chdir(%s), falling back to %s", dataDir.c_str(), baseDir);
            chdir(baseDir);
        }
    }

    return orbiter_main(argc, const_cast<const char **>(argv));
}

#endif

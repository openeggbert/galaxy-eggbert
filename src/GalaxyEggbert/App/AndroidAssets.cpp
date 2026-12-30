#include "AndroidAssets.hpp"

// Android only: unpacks the game's files from the APK to a place where they can be read by name. They are
// read with Android's own asset manager: SDL_LoadFile() would find the copy of an older version first.
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_system.h>

#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>

namespace GalaxyEggbert::App
{
    namespace
    {
        constexpr const char* kManifest = "assets.txt";
        constexpr const char* kCopiedManifest = ".assets.txt"; // written last: the copy is whole

        // The APK's files; null when Android does not give them.
        AAssetManager* PackagedFiles()
        {
            auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
            auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
            if (env == nullptr || activity == nullptr)
            {
                return nullptr;
            }
            const jclass type = env->GetObjectClass(activity);
            const jmethodID getAssets = env->GetMethodID(type, "getAssets", "()Landroid/content/res/AssetManager;");
            const jobject manager = env->CallObjectMethod(activity, getAssets);
            // Kept until the program ends: what is returned lives only as long as the Java object.
            const jobject kept = env->NewGlobalRef(manager);
            env->DeleteLocalRef(manager);
            env->DeleteLocalRef(type);
            env->DeleteLocalRef(activity);
            return AAssetManager_fromJava(env, kept);
        }

        bool ReadAsset(AAssetManager* files, const std::string& name, std::string& out)
        {
            AAsset* asset = AAssetManager_open(files, name.c_str(), AASSET_MODE_STREAMING);
            if (asset == nullptr)
            {
                return false;
            }
            out.resize(static_cast<std::size_t>(AAsset_getLength64(asset)));
            std::size_t read = 0;
            while (read < out.size())
            {
                const int count = AAsset_read(asset, out.data() + read, out.size() - read);
                if (count <= 0)
                {
                    break;
                }
                read += static_cast<std::size_t>(count);
            }
            AAsset_close(asset);
            return read == out.size();
        }

        bool WriteFile(const std::string& name, const std::string& data)
        {
            std::error_code error;
            const std::filesystem::path path(name);
            if (path.has_parent_path())
            {
                std::filesystem::create_directories(path.parent_path(), error);
            }
            const std::string part = name + ".part";
            {
                std::ofstream out(part, std::ios::binary | std::ios::trunc);
                out.write(data.data(), static_cast<std::streamsize>(data.size()));
                if (!out)
                {
                    return false;
                }
            }
            std::filesystem::rename(part, path, error);
            return !error;
        }
    }

    bool PrepareAndroidAssets()
    {
        const char* storage = SDL_GetAndroidInternalStoragePath();
        if (storage == nullptr)
        {
            SDL_Log("GalaxyEggbert: no internal storage: %s", SDL_GetError());
            return false;
        }
        std::error_code error;
        std::filesystem::current_path(storage, error);
        if (error)
        {
            SDL_Log("GalaxyEggbert: cannot work in %s: %s", storage, error.message().c_str());
            return false;
        }
        AAssetManager* files = PackagedFiles();
        std::string manifest;
        if (files == nullptr || !ReadAsset(files, kManifest, manifest))
        {
            SDL_Log("GalaxyEggbert: the APK's %s cannot be read", kManifest);
            return false;
        }
        {
            std::ifstream in(kCopiedManifest, std::ios::binary);
            const std::string copied((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (copied == manifest)
            {
                return true;
            }
        }
        std::istringstream lines(manifest);
        std::string name;
        std::string data;
        int copied = 0;
        while (std::getline(lines, name))
        {
            if (name.empty() || name[0] == '#')
            {
                continue;
            }
            if (!ReadAsset(files, name, data) || !WriteFile(name, data))
            {
                SDL_Log("GalaxyEggbert: cannot copy the asset %s", name.c_str());
                return false;
            }
            ++copied;
        }
        if (!WriteFile(kCopiedManifest, manifest))
        {
            return false;
        }
        SDL_Log("GalaxyEggbert: copied %d assets into %s", copied, storage);
        return true;
    }

    void RedirectStdioToLogcat()
    {
        int fds[2];
        if (pipe(fds) != 0)
        {
            return;
        }
        std::setvbuf(stdout, nullptr, _IOLBF, 0);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[1]);
        std::thread([reader = fds[0]]() {
            std::string line;
            char buffer[512];
            for (ssize_t n; (n = read(reader, buffer, sizeof buffer)) > 0;)
            {
                for (ssize_t i = 0; i < n; ++i)
                {
                    if (buffer[i] == '\n')
                    {
                        __android_log_write(ANDROID_LOG_INFO, "GalaxyEggbert", line.c_str());
                        line.clear();
                    }
                    else
                    {
                        line += buffer[i];
                    }
                }
            }
        }).detach();
    }
}

#include <GalaxyEggbert/Net/KeptSignIn.hpp>

#include <array>
#include <optional>
#include <sstream>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
// After windows.h.
#include <dpapi.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace GalaxyEggbert::Net::Server
{
    namespace
    {
        constexpr std::size_t kLongestFile = 4096; // two short lines
    }

#if defined(_WIN32)
    // Opened so that no other program can open it as well. Its content is sealed by Windows for this user.
    struct KeptSignIn::File
    {
        HANDLE handle = INVALID_HANDLE_VALUE;

        explicit File(const std::filesystem::path& path)
            : handle(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr))
        {
        }
        ~File()
        {
            if (IsOpen())
            {
                CloseHandle(handle);
            }
        }
        File(const File&) = delete;
        File& operator=(const File&) = delete;

        [[nodiscard]] bool IsOpen() const { return handle != INVALID_HANDLE_VALUE; }

        static std::optional<std::string> Sealed(const std::string& bytes, bool seal)
        {
            DATA_BLOB in{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()))};
            DATA_BLOB out{};
            const BOOL done = seal ? CryptProtectData(&in, L"Galaxy Eggbert", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                                   : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
            if (!done)
            {
                return std::nullopt;
            }
            std::string result(reinterpret_cast<const char*>(out.pbData), out.cbData);
            LocalFree(out.pbData);
            return result;
        }

        [[nodiscard]] std::string Read() const
        {
            std::array<char, kLongestFile> bytes{};
            DWORD size = 0;
            SetFilePointer(handle, 0, nullptr, FILE_BEGIN);
            if (!ReadFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &size, nullptr))
            {
                return {};
            }
            const std::string sealed(bytes.data(), size);
            // What Windows seals begins with the number 1. Windows refuses anything else by itself; Wine may crash.
            if (!sealed.starts_with(std::string_view("\1\0\0\0", 4)))
            {
                return {};
            }
            return Sealed(sealed, false).value_or(std::string());
        }

        void Write(const std::string& text) const
        {
            const std::string bytes = text.empty() ? text : Sealed(text, true).value_or(std::string());
            DWORD written = 0;
            SetFilePointer(handle, 0, nullptr, FILE_BEGIN);
            SetEndOfFile(handle);
            if (!bytes.empty())
            {
                WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
            }
            FlushFileBuffers(handle);
        }
    };
#else
    struct KeptSignIn::File
    {
        int descriptor = -1;

        explicit File(const std::filesystem::path& path)
            : descriptor(open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, S_IRUSR | S_IWUSR))
        {
            // For this user only, also when the file was there before; and for one running game.
            if (IsOpen() && (fchmod(descriptor, S_IRUSR | S_IWUSR) != 0 || flock(descriptor, LOCK_EX | LOCK_NB) != 0))
            {
                close(descriptor);
                descriptor = -1;
            }
        }
        ~File()
        {
            if (IsOpen())
            {
                close(descriptor);
            }
        }
        File(const File&) = delete;
        File& operator=(const File&) = delete;

        [[nodiscard]] bool IsOpen() const { return descriptor >= 0; }

        [[nodiscard]] std::string Read() const
        {
            std::array<char, kLongestFile> bytes{};
            const ssize_t size = pread(descriptor, bytes.data(), bytes.size(), 0);
            return size > 0 ? std::string(bytes.data(), static_cast<std::size_t>(size)) : std::string();
        }

        void Write(const std::string& text) const
        {
            // Half a file is no token: then the password is asked again, that is all.
            if (ftruncate(descriptor, 0) == 0 && pwrite(descriptor, text.data(), text.size(), 0) >= 0)
            {
                fsync(descriptor);
            }
        }
    };
#endif

    KeptSignIn::KeptSignIn(const std::filesystem::path& file)
    {
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        file_ = std::make_unique<File>(file);
        if (!file_->IsOpen())
        {
            file_.reset();
        }
    }

    KeptSignIn::~KeptSignIn() = default;

    std::string KeptSignIn::Load(const std::string& server) const
    {
        std::istringstream lines(file_ != nullptr ? file_->Read() : std::string());
        std::string ofServer, refreshToken;
        std::getline(lines, ofServer);
        std::getline(lines, refreshToken);
        return ofServer == server ? refreshToken : std::string();
    }

    void KeptSignIn::Save(const std::string& server, const std::string& refreshToken)
    {
        if (file_ != nullptr)
        {
            file_->Write(refreshToken.empty() ? std::string() : server + '\n' + refreshToken + '\n');
        }
    }
}

#include "OcctCsgWorker.hpp"

#include "OcctCsg.hpp"

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>

#include <boost/dll/runtime_symbol_info.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "base/error.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <spawn.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

extern "C" char** environ;
#endif

namespace HsBa::Slicer
{
namespace
{
constexpr std::array<char, 8> kRequestMagic = {'H', 'S', 'B', 'A', 'C', 'S', 'G', '1'};
constexpr auto kWorkerTimeout = std::chrono::minutes(10);

class TemporaryWorkspace
{
public:
    TemporaryWorkspace()
    {
        std::error_code error;
        const std::filesystem::path base = std::filesystem::temp_directory_path(error);
        if (error)
        {
            throw IOError("Unable to locate the temporary directory for the CSG worker: " + error.message());
        }

#ifndef _WIN32
        std::string pattern = (base / "hsba_csg_XXXXXX").string();
        std::vector<char> writablePattern(pattern.begin(), pattern.end());
        writablePattern.push_back('\0');
        if (::mkdtemp(writablePattern.data()) == nullptr)
        {
            throw IOError("Unable to create the temporary CSG workspace (POSIX error " +
                          std::to_string(errno) + ")");
        }
        myPath = std::filesystem::path(writablePattern.data());
#else
        static std::atomic_uint64_t sequence = 0;
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const std::string name =
                "hsba_csg_" + std::to_string(timestamp) + "_" + std::to_string(sequence.fetch_add(1));
            const std::filesystem::path candidate = base / name;
            error.clear();
            if (std::filesystem::create_directory(candidate, error))
            {
                myPath = candidate;
                break;
            }
            if (error && error != std::errc::file_exists)
            {
                throw IOError("Unable to create the temporary CSG workspace: " + error.message());
            }
        }
        if (myPath.empty())
        {
            throw IOError("Unable to allocate a unique temporary CSG workspace");
        }
#endif
    }

    ~TemporaryWorkspace()
    {
        std::error_code ignored;
        std::filesystem::remove_all(myPath, ignored);
    }

    const std::filesystem::path& Path() const
    {
        return myPath;
    }

    TemporaryWorkspace(const TemporaryWorkspace&) = delete;
    TemporaryWorkspace& operator=(const TemporaryWorkspace&) = delete;

private:
    std::filesystem::path myPath;
};

void WriteUint64(std::ostream& output, std::uint64_t value)
{
    for (unsigned int index = 0; index < 8; ++index)
    {
        output.put(static_cast<char>(value & 0xffU));
        value >>= 8U;
    }
}

bool ReadUint64(std::istream& input, std::uint64_t& value)
{
    value = 0;
    for (unsigned int index = 0; index < 8; ++index)
    {
        const int byte = input.get();
        if (byte == std::char_traits<char>::eof())
        {
            return false;
        }
        value |= static_cast<std::uint64_t>(static_cast<unsigned char>(byte)) << (index * 8U);
    }
    return true;
}

void WriteRequest(const std::filesystem::path& path, std::string_view script, std::string_view shapeName)
{
    if (script.size() > static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()) ||
        shapeName.size() > static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))
    {
        throw InvalidArgumentError("CSG script or shape name is too large");
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        throw IOError("Unable to create the CSG worker request");
    }
    output.write(kRequestMagic.data(), static_cast<std::streamsize>(kRequestMagic.size()));
    WriteUint64(output, static_cast<std::uint64_t>(script.size()));
    WriteUint64(output, static_cast<std::uint64_t>(shapeName.size()));
    output.write(script.data(), static_cast<std::streamsize>(script.size()));
    output.write(shapeName.data(), static_cast<std::streamsize>(shapeName.size()));
    output.flush();
    if (!output)
    {
        throw IOError("Unable to write the CSG worker request");
    }
}

std::filesystem::path WorkerPath()
{
    if (const char* const configuredPath = std::getenv("HSBA_CSG_WORKER_PATH");
        configuredPath != nullptr && configuredPath[0] != '\0')
    {
        const std::filesystem::path path = std::filesystem::u8path(configuredPath);
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error))
        {
            return path;
        }
        throw NotFoundError("HSBA_CSG_WORKER_PATH does not name a CSG worker executable");
    }

    std::error_code error;
    const boost::dll::fs::path symbolPath = boost::dll::symbol_location(ShapeFromCsgScript, error);
    if (error || symbolPath.empty())
    {
        throw NotFoundError("Unable to locate the module containing the CSG bridge");
    }
    const std::filesystem::path modulePath(symbolPath.native());
#ifdef _WIN32
    constexpr char kWorkerFileName[] = "HsBaCsgWorker.exe";
#else
    constexpr char kWorkerFileName[] = "HsBaCsgWorker";
#endif
    error.clear();
    const std::filesystem::path adjacentWorker = modulePath.parent_path() / kWorkerFileName;
    if (std::filesystem::is_regular_file(adjacentWorker, error))
    {
        return adjacentWorker;
    }

#ifdef HSBA_CSG_WORKER_INSTALL_BINDIR
    for (std::filesystem::path installRoot = modulePath.parent_path(); !installRoot.empty();
         installRoot = installRoot.parent_path())
    {
        const std::filesystem::path installedWorker = installRoot / HSBA_CSG_WORKER_INSTALL_BINDIR / kWorkerFileName;
        error.clear();
        if (std::filesystem::is_regular_file(installedWorker, error))
        {
            return installedWorker;
        }
        if (installRoot == installRoot.root_path())
        {
            break;
        }
    }
#endif
    throw NotFoundError("CSG worker executable is missing beside the CSG bridge module");
}

#ifdef _WIN32
std::wstring QuoteWindowsArgument(std::wstring_view argument)
{
    std::wstring quoted = L"\"";
    std::size_t backslashes = 0;
    for (const wchar_t character : argument)
    {
        if (character == L'\\')
        {
            ++backslashes;
            continue;
        }
        if (character == L'"')
        {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(character);
            backslashes = 0;
            continue;
        }
        quoted.append(backslashes, L'\\');
        quoted.push_back(character);
        backslashes = 0;
    }
    quoted.append(backslashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

struct ProcessHandles
{
    HANDLE process = nullptr;
    HANDLE thread = nullptr;

    ~ProcessHandles()
    {
        if (thread != nullptr)
        {
            CloseHandle(thread);
        }
        if (process != nullptr)
        {
            CloseHandle(process);
        }
    }
};

int RunWorkerProcess(const std::filesystem::path& workerPath, const std::filesystem::path& requestPath,
                     const std::filesystem::path& resultPath, const std::filesystem::path& errorPath)
{
    std::wstring commandLine = QuoteWindowsArgument(workerPath.native());
    commandLine += L" --request ";
    commandLine += QuoteWindowsArgument(requestPath.native());
    commandLine += L" --result ";
    commandLine += QuoteWindowsArgument(resultPath.native());
    commandLine += L" --error ";
    commandLine += QuoteWindowsArgument(errorPath.native());
    std::vector<wchar_t> writableCommandLine(commandLine.begin(), commandLine.end());
    writableCommandLine.push_back(L'\0');

    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo{};
    if (!CreateProcessW(workerPath.c_str(), writableCommandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startupInfo, &processInfo))
    {
        throw RuntimeError("Unable to start the CSG worker (Windows error " + std::to_string(GetLastError()) + ")");
    }
    ProcessHandles handles{processInfo.hProcess, processInfo.hThread};

    constexpr DWORD timeoutMilliseconds = static_cast<DWORD>(
        std::chrono::duration_cast<std::chrono::milliseconds>(kWorkerTimeout).count());
    const DWORD waitResult = WaitForSingleObject(handles.process, timeoutMilliseconds);
    if (waitResult == WAIT_TIMEOUT)
    {
        TerminateProcess(handles.process, 1);
        WaitForSingleObject(handles.process, INFINITE);
        throw TimeoutError("CSG worker exceeded the 600-second execution limit");
    }
    if (waitResult != WAIT_OBJECT_0)
    {
        const DWORD error = GetLastError();
        TerminateProcess(handles.process, 1);
        WaitForSingleObject(handles.process, INFINITE);
        throw RuntimeError("Unable to wait for the CSG worker (Windows error " + std::to_string(error) + ")");
    }

    DWORD exitCode = 0;
    if (!GetExitCodeProcess(handles.process, &exitCode))
    {
        throw RuntimeError("Unable to read the CSG worker exit code (Windows error " +
                           std::to_string(GetLastError()) + ")");
    }
    return static_cast<int>(exitCode);
}
#else
int RunWorkerProcess(const std::filesystem::path& workerPath, const std::filesystem::path& requestPath,
                     const std::filesystem::path& resultPath, const std::filesystem::path& errorPath)
{
    const std::string worker = workerPath.string();
    const std::string request = requestPath.string();
    const std::string result = resultPath.string();
    const std::string error = errorPath.string();
    std::array<char*, 8> arguments = {const_cast<char*>(worker.c_str()), const_cast<char*>("--request"),
                                      const_cast<char*>(request.c_str()), const_cast<char*>("--result"),
                                      const_cast<char*>(result.c_str()), const_cast<char*>("--error"),
                                      const_cast<char*>(error.c_str()), nullptr};

    pid_t process = 0;
    const int spawnError = posix_spawn(&process, worker.c_str(), nullptr, nullptr, arguments.data(), environ);
    if (spawnError != 0)
    {
        throw RuntimeError("Unable to start the CSG worker (POSIX error " + std::to_string(spawnError) + ")");
    }

    const auto deadline = std::chrono::steady_clock::now() + kWorkerTimeout;
    int status = 0;
    while (std::chrono::steady_clock::now() < deadline)
    {
        const pid_t waitResult = waitpid(process, &status, WNOHANG);
        if (waitResult == process)
        {
            if (WIFEXITED(status))
            {
                return WEXITSTATUS(status);
            }
            if (WIFSIGNALED(status))
            {
                return 128 + WTERMSIG(status);
            }
            return -1;
        }
        if (waitResult == -1 && errno != EINTR)
        {
            const int waitError = errno;
            kill(process, SIGKILL);
            while (waitpid(process, &status, 0) == -1 && errno == EINTR)
            {
            }
            throw RuntimeError("Unable to wait for the CSG worker (POSIX error " + std::to_string(waitError) + ")");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    kill(process, SIGKILL);
    while (waitpid(process, &status, 0) == -1 && errno == EINTR)
    {
    }
    throw TimeoutError("CSG worker exceeded the 600-second execution limit");
}
#endif

std::string ReadErrorMessage(const std::filesystem::path& path, char& errorType)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        return {};
    }
    const int type = input.get();
    if (type == std::char_traits<char>::eof())
    {
        return {};
    }
    errorType = static_cast<char>(type);
    if (input.get() != '\n')
    {
        errorType = '\0';
        return {};
    }
    constexpr std::size_t kMaxErrorBytes = 64 * 1024;
    std::string message;
    message.reserve(kMaxErrorBytes);
    std::array<char, 4096> buffer{};
    while (input && message.size() < kMaxErrorBytes)
    {
        const auto remaining = kMaxErrorBytes - message.size();
        const auto chunkSize = static_cast<std::streamsize>(std::min(remaining, buffer.size()));
        input.read(buffer.data(), chunkSize);
        message.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
    }
    return message;
}

[[noreturn]] void ThrowWorkerError(const std::filesystem::path& errorPath, int exitCode)
{
    char errorType = '\0';
    std::string message = ReadErrorMessage(errorPath, errorType);
    if (message.empty())
    {
        throw RuntimeError("CSG worker exited without a result (exit code " + std::to_string(exitCode) + ")");
    }
    switch (errorType)
    {
    case 'I':
        throw InvalidArgumentError(message);
    case 'N':
        throw NotFoundError(message);
    case 'S':
        throw NotSupportedError(message);
    case 'O':
        throw IOError(message);
    default:
        throw RuntimeError(message);
    }
}

bool WriteWorkerError(const std::filesystem::path& path, char errorType, std::string_view message)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        return false;
    }
    output.put(errorType);
    output.put('\n');
    output.write(message.data(), static_cast<std::streamsize>(message.size()));
    output.flush();
    return static_cast<bool>(output);
}

bool ReadRequest(const std::filesystem::path& path, std::string& script, std::string& shapeName)
{
    std::ifstream input(path, std::ios::binary);
    std::array<char, kRequestMagic.size()> magic{};
    if (!input.read(magic.data(), static_cast<std::streamsize>(magic.size())) || magic != kRequestMagic)
    {
        return false;
    }

    std::uint64_t scriptSize = 0;
    std::uint64_t shapeNameSize = 0;
    if (!ReadUint64(input, scriptSize) || !ReadUint64(input, shapeNameSize) ||
        scriptSize > std::numeric_limits<std::size_t>::max() ||
        shapeNameSize > std::numeric_limits<std::size_t>::max() ||
        scriptSize > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()) ||
        shapeNameSize > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()))
    {
        return false;
    }
    script.resize(static_cast<std::size_t>(scriptSize));
    shapeName.resize(static_cast<std::size_t>(shapeNameSize));
    if (!input.read(script.data(), static_cast<std::streamsize>(scriptSize)) ||
        !input.read(shapeName.data(), static_cast<std::streamsize>(shapeNameSize)))
    {
        return false;
    }
    return input.peek() == std::char_traits<char>::eof();
}
}  // namespace

TopoDS_Shape ShapeFromCsgScript(std::string_view script, std::string_view shapeName)
{
    if (script.empty())
    {
        throw InvalidArgumentError("Empty CSG script");
    }
    if (script.find('\0') != std::string_view::npos || shapeName.find('\0') != std::string_view::npos)
    {
        throw InvalidArgumentError("CSG script and shape name must not contain a NUL byte");
    }

    TemporaryWorkspace workspace;
    const std::filesystem::path requestPath = workspace.Path() / "request.bin";
    const std::filesystem::path resultPath = workspace.Path() / "result.brep";
    const std::filesystem::path errorPath = workspace.Path() / "error.txt";
    WriteRequest(requestPath, script, shapeName);

    const std::filesystem::path workerPath = WorkerPath();
    const int exitCode = RunWorkerProcess(workerPath, requestPath, resultPath, errorPath);
    if (exitCode != 0)
    {
        ThrowWorkerError(errorPath, exitCode);
    }

    std::ifstream input(resultPath, std::ios::binary);
    if (!input)
    {
        throw RuntimeError("CSG worker exited without writing a B-Rep result");
    }
    TopoDS_Shape shape;
    BRep_Builder builder;
    BRepTools::Read(shape, input, builder);
    if (shape.IsNull())
    {
        throw IOError("CSG worker produced a null B-Rep result");
    }
    return shape;
}
}  // namespace HsBa::Slicer

namespace HsBa::Slicer::Detail
{
int ExecuteCsgWorker(const std::filesystem::path& requestPath, const std::filesystem::path& resultPath,
                     const std::filesystem::path& errorPath)
{
    std::string script;
    std::string shapeName;
    if (!ReadRequest(requestPath, script, shapeName))
    {
        WriteWorkerError(errorPath, 'O', "Invalid CSG worker request");
        return 2;
    }

    const CsgEvaluationResult evaluation = EvaluateCsgScriptInProcess(script, shapeName);
    if (evaluation.error != CsgEvaluationError::None)
    {
        WriteWorkerError(errorPath, static_cast<char>(evaluation.error), evaluation.message);
        return 1;
    }
    std::ofstream output(resultPath, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        WriteWorkerError(errorPath, 'O', "Unable to create the CSG worker result");
        return 2;
    }
    BRepTools::Write(evaluation.shape, output);
    output.flush();
    if (!output)
    {
        WriteWorkerError(errorPath, 'O', "Unable to write the CSG worker result");
        return 2;
    }
    return 0;
}
}  // namespace HsBa::Slicer::Detail

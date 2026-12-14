#include "OcctCsgWorker.hpp"

#ifdef _WIN32
int wmain(const int argc, wchar_t** argv)
{
    if (argc != 7 || std::wstring_view(argv[1]) != L"--request" || std::wstring_view(argv[3]) != L"--result" ||
        std::wstring_view(argv[5]) != L"--error")
    {
        return 64;
    }

    return HsBa::Slicer::Detail::ExecuteCsgWorker(argv[2], argv[4], argv[6]);
}
#else
int main(const int argc, char** argv)
{
    if (argc != 7 || std::string_view(argv[1]) != "--request" || std::string_view(argv[3]) != "--result" ||
        std::string_view(argv[5]) != "--error")
    {
        return 64;
    }

    return HsBa::Slicer::Detail::ExecuteCsgWorker(argv[2], argv[4], argv[6]);
}
#endif

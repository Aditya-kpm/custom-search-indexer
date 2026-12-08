#include <windows.h>
#include <filter.h>
#include <ntquery.h>
#include <iostream>
#include <string>

#pragma comment(lib, "ntquery.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

int wmain(int argc, wchar_t** argv) {
    const wchar_t* target = (argc > 1) ? argv[1] : L"sample.pdf";
    CoInitialize(NULL);
    
    IFilter* pFilter = nullptr;
    HRESULT hr = LoadIFilter(target, 0, (void**)&pFilter);
    
    if (SUCCEEDED(hr)) {
        std::cout << "IFilter loaded successfully!\n";
        pFilter->Release();
    } else {
        std::cout << "IFilter load failed or file not found (expected for dummy): " << std::hex << hr << "\n";
    }
    
    CoUninitialize();
    return 0;
}

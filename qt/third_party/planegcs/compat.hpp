// FreeCAD host ABI and diagnostic output for the standalone build.
#pragma once
#include <cstdio>
#define SketcherExport
namespace Base {
struct ConsoleSink {
    template<class... Args> void log(const char *format, Args... args) const {
        if constexpr (sizeof...(args)==0) std::fputs(format,stderr);
        else std::fprintf(stderr,format,args...);
    }
    template<class... Args> void warning(const char *format, Args... args) const {
        log(format,args...);
    }
};
inline ConsoleSink Console() { return {}; }
}

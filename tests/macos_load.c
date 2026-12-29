// Resolve the real installed bundle in a separate process. Do not call any
// plugin callback or XPLM function without a running simulator.
#include <dlfcn.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    void *image = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!image) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    const char *entries[] = {"XPluginStart", "XPluginEnable", "XPluginDisable", "XPluginStop",
                             "XPluginReceiveMessage"};
    for (unsigned i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i) {
        if (!dlsym(image, entries[i])) {
            fprintf(stderr, "%s\n", dlerror());
            return 1;
        }
    }
    return dlclose(image) != 0;
}
